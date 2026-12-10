#include "internal/ConnectionCore.hpp"

#include "internal/Unix/Endian.hpp"
#include "internal/Unix/Framing.hpp"
#include "internal/Unix/UnixSocket.hpp"

#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace kc::link::detail {

    namespace {

        std::uint8_t wireKind(MessageKind kind) {
            switch (kind) {
                case MessageKind::Request: return envelopeRequest;
                case MessageKind::Response: return envelopeResponse;
                case MessageKind::OneWay:
                default: return envelopeOneWay;
            }
        }

        MessageKind messageKind(std::uint8_t value) {
            switch (value) {
                case envelopeRequest: return MessageKind::Request;
                case envelopeResponse: return MessageKind::Response;
                case envelopeOneWay: return MessageKind::OneWay;
                default: throw std::runtime_error("KCLink: invalid message kind");
            }
        }

    }

    ConnectionCore::ConnectionCore(UniqueFd descriptor) noexcept
        : socket(std::move(descriptor)) {
        setNonBlocking(socket);
    }

    int ConnectionCore::handle() const noexcept {
        std::lock_guard lock(mutex);
        return socket.get();
    }

    bool ConnectionCore::isOpen() const noexcept {
        std::lock_guard lock(mutex);
        return socket.valid();
    }

    pid_t ConnectionCore::peerProcessId() const {
        std::lock_guard lock(mutex);
        return kc::link::detail::peerProcessId(socket);
    }

    void ConnectionCore::attachWakeTarget(WeakWakeTarget target) noexcept {
        std::lock_guard lock(mutex);
        wakeTarget = std::move(target);
    }

    std::shared_ptr<RequestRegistry> ConnectionCore::requestRegistry() const noexcept {
        return requests;
    }

    bool ConnectionCore::hasPendingWriteLocked() const noexcept {
        return pendingOffset < pendingSend.size();
    }

    bool ConnectionCore::hasPendingWrite() const noexcept {
        std::lock_guard lock(mutex);
        return hasPendingWriteLocked();
    }

    void ConnectionCore::wakeLoop() const noexcept {
        WeakWakeTarget target;
        {
            std::lock_guard lock(mutex);
            target = wakeTarget;
        }
        if (auto locked = target.lock()) locked->wake();
    }

    bool ConnectionCore::flushLocked() {
        while (pendingOffset < pendingSend.size()) {
            const auto count = ::send(socket.get(), pendingSend.data() + pendingOffset,
                                      pendingSend.size() - pendingOffset, MSG_NOSIGNAL);
            if (count > 0) {
                pendingOffset += static_cast<std::size_t>(count);
                continue;
            }
            if (count < 0 && errno == EINTR) continue;
            if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return false;
            if (count == 0) throw std::runtime_error("KCLink: socket closed while sending");
            throw std::system_error(errno, std::generic_category(), "send");
        }

        pendingSend.clear();
        pendingOffset = 0;
        return true;
    }

    bool ConnectionCore::flushPendingWrite() {
        std::lock_guard lock(mutex);
        return flushLocked();
    }

    bool ConnectionCore::consumeCloseAfterFlush() noexcept {
        std::lock_guard lock(mutex);
        if (!closeAfterFlush) return false;
        closeAfterFlush = false;
        return true;
    }

    bool ConnectionCore::handleResponse(const Message& message) {
        return requests->deliver(message.requestId(), message);
    }

    void ConnectionCore::clearPendingRequests() noexcept {
        requests->failAll("connection lost");
    }

    void ConnectionCore::queueBytesLocked(const std::uint8_t* data, std::size_t size) {
        if (size == 0) return;
        if (!socket.valid()) throw std::logic_error("KCLink: send on a closed connection");
        pendingSend.insert(pendingSend.end(), data, data + size);
        flushLocked();
    }

    void ConnectionCore::writeFrameLocked(std::uint8_t flags, std::uint64_t totalLength,
                                          const std::uint8_t* data, std::size_t size) {
        if (!socket.valid()) throw std::logic_error("KCLink: send on a closed connection");
        if (size > maxChunkSize) throw std::length_error("KCLink: frame exceeds the chunk limit");

        std::uint8_t header[frameHeaderSize];
        encodeFrameHeader(header, flags, size, totalLength);
        queueBytesLocked(header, sizeof(header));
        if (size != 0) queueBytesLocked(data, size);
    }

    void ConnectionCore::sendWithMetadataLocked(MessageKind kind, RequestId id,
                                                const Message& message) {
        if (!socket.valid()) throw std::logic_error("KCLink: send on a closed connection");
        if (sending) throw std::logic_error("KCLink: a chunked message is already in progress");

        const auto& payload = message.payload();
        if (payload.size() > maxLogicalMessageSize)
            throw std::length_error("KCLink: message exceeds the configured size limit");

        const std::uint64_t total = envelopeSize + static_cast<std::uint64_t>(payload.size());
        std::uint8_t envelope[envelopeSize];
        encodeEnvelope(envelope, wireKind(kind), id);

        if (payload.empty()) {
            writeFrameLocked(flagStart | flagEnd, total, envelope, envelopeSize);
            return;
        }

        writeFrameLocked(flagStart, total, envelope, envelopeSize);

        std::size_t offset = 0;
        while (offset < payload.size()) {
            const std::size_t chunk =
                std::min(maxChunkSize, payload.size() - offset);
            const std::uint8_t flags =
                (offset + chunk == payload.size()) ? flagEnd : 0;
            writeFrameLocked(flags, total, payload.data() + offset, chunk);
            offset += chunk;
        }
    }

    void ConnectionCore::sendMessage(const Message& message) {
        bool wake = false;
        {
            std::lock_guard lock(mutex);
            sendWithMetadataLocked(message.kind(), message.requestId(), message);
            wake = hasPendingWriteLocked();
        }
        if (wake) wakeLoop();
    }

    void ConnectionCore::sendResponse(RequestId id, const Message& message) {
        bool wake = false;
        {
            std::lock_guard lock(mutex);
            sendWithMetadataLocked(MessageKind::Response, id, message);
            wake = hasPendingWriteLocked();
        }
        if (wake) wakeLoop();
    }

    void ConnectionCore::beginMessage(std::uint64_t totalPayloadSize) {
        bool wake = false;
        {
            std::lock_guard lock(mutex);
            if (!socket.valid()) throw std::logic_error("KCLink: send on a closed connection");
            if (sending) throw std::logic_error("KCLink: a chunked message is already in progress");
            if (totalPayloadSize > maxLogicalMessageSize)
                throw std::length_error("KCLink: message exceeds the configured size limit");

            std::uint8_t envelope[envelopeSize];
            encodeEnvelope(envelope, envelopeOneWay, 0);
            writeFrameLocked(flagStart, envelopeSize + totalPayloadSize,
                             envelope, envelopeSize);
            sending = true;
            sendExpected = totalPayloadSize;
            sendWritten = 0;
            wake = hasPendingWriteLocked();
        }
        if (wake) wakeLoop();
    }

    void ConnectionCore::appendChunk(std::span<const std::uint8_t> chunk) {
        bool wake = false;
        {
            std::lock_guard lock(mutex);
            if (!sending) throw std::logic_error("KCLink: no chunked message in progress");
            if (chunk.empty()) return;
            if (sendWritten + chunk.size() > sendExpected)
                throw std::length_error("KCLink: chunked message exceeds its announced size");

            std::size_t offset = 0;
            while (offset < chunk.size()) {
                const std::size_t size = std::min(maxChunkSize, chunk.size() - offset);
                writeFrameLocked(0, envelopeSize + sendExpected,
                                 chunk.data() + offset, size);
                offset += size;
                sendWritten += size;
            }
            wake = hasPendingWriteLocked();
        }
        if (wake) wakeLoop();
    }

    void ConnectionCore::endMessage() {
        bool wake = false;
        {
            std::lock_guard lock(mutex);
            if (!sending) throw std::logic_error("KCLink: no chunked message in progress");
            if (sendWritten != sendExpected)
                throw std::length_error("KCLink: chunked message is shorter than announced");

            writeFrameLocked(flagEnd, envelopeSize + sendExpected, nullptr, 0);
            sending = false;
            sendExpected = 0;
            sendWritten = 0;
            wake = hasPendingWriteLocked();
        }
        if (wake) wakeLoop();
    }

    bool ConnectionCore::isSendingMessage() const noexcept {
        std::lock_guard lock(mutex);
        return sending;
    }

    void ConnectionCore::setMaxMessageSize(std::uint64_t size) noexcept {
        std::lock_guard lock(mutex);
        maxLogicalMessageSize = size;
    }

    std::uint64_t ConnectionCore::maxMessageSize() const noexcept {
        std::lock_guard lock(mutex);
        return maxLogicalMessageSize;
    }

    void ConnectionCore::resetReceiveStateLocked() noexcept {
        receivePayload.clear();
        receiveExpected = 0;
        receiving = false;
    }

    void ConnectionCore::abortLocked() noexcept {
        closeSocket(socket);
        pendingSend.clear();
        pendingOffset = 0;
        closeAfterFlush = false;
        sending = false;
        sendExpected = 0;
        sendWritten = 0;
        resetReceiveStateLocked();
        requests->clear();
    }

    void ConnectionCore::abort() noexcept {
        std::lock_guard lock(mutex);
        abortLocked();
    }

    void ConnectionCore::disconnect() {
        bool wake = false;
        {
            std::lock_guard lock(mutex);
            if (!socket.valid()) return;
            if (sending) {
                abortLocked();
                return;
            }

            try {
                writeFrameLocked(flagDisconnect, 0, nullptr, 0);
                if (hasPendingWriteLocked()) {
                    closeAfterFlush = true;
                    wake = true;
                } else {
                    abortLocked();
                }
            } catch (...) {
                abortLocked();
            }
        }
        if (wake) wakeLoop();
    }

    ReceiveStatus ConnectionCore::tryReceive(Message& message) {
        std::lock_guard lock(mutex);
        if (!socket.valid()) return ReceiveStatus::PeerLost;

        if (!peerEof) {
            std::uint8_t chunk[64 * 1024];
            while (true) {
                const auto count = ::recv(socket.get(), chunk, sizeof(chunk), 0);
                if (count > 0) {
                    receiveBuffer.insert(receiveBuffer.end(), chunk, chunk + count);
                    continue;
                }
                if (count == 0) {
                    peerEof = true;
                    break;
                }
                if (errno == EINTR) continue;
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                peerEof = true;
                break;
            }
        }

        while (receiveBuffer.size() >= frameHeaderSize) {
            const FrameHeader header = decodeFrameHeader(receiveBuffer.data());

            if (header.chunkLength > maxChunkSize) {
                const std::string detail = "KCLink: received frame exceeds the chunk limit chunk=" +
                    std::to_string(header.chunkLength) + " flags=" +
                    std::to_string(header.flags) + " total=" +
                    std::to_string(header.totalLength) + " buf=" +
                    std::to_string(receiveBuffer.size()) + " receiving=" +
                    std::to_string(receiving);
                abortLocked();
                throw std::length_error(detail);
            }
            if (receiveBuffer.size() < frameHeaderSize + header.chunkLength) break;

            const std::uint8_t* framePayload = receiveBuffer.data() + frameHeaderSize;

            if (header.flags & flagDisconnect) {
                resetReceiveStateLocked();
                return ReceiveStatus::GracefulClose;
            }

            const bool start = (header.flags & flagStart) != 0;
            const bool end = (header.flags & flagEnd) != 0;

            if (start) {
                if (receiving) {
                    abortLocked();
                    throw std::runtime_error("KCLink: received START while a message is in progress");
                }
                if (header.totalLength < envelopeSize ||
                    header.totalLength - envelopeSize > maxLogicalMessageSize) {
                    abortLocked();
                    throw std::length_error("KCLink: received message exceeds the size limit");
                }
                receiving = true;
                receiveExpected = header.totalLength;
                receivePayload.clear();
                receivePayload.reserve(static_cast<std::size_t>(header.totalLength));
            } else if (!receiving) {
                const std::string detail = "KCLink: received a frame without START flags=" +
                    std::to_string(header.flags) + " len=" +
                    std::to_string(header.chunkLength) + " total=" +
                    std::to_string(header.totalLength) + " buf=" +
                    std::to_string(receiveBuffer.size());
                abortLocked();
                throw std::runtime_error(detail);
            } else if (header.totalLength != receiveExpected) {
                abortLocked();
                throw std::runtime_error("KCLink: inconsistent total length across chunks");
            }

            receivePayload.insert(receivePayload.end(), framePayload,
                                  framePayload + header.chunkLength);
            receiveBuffer.erase(receiveBuffer.begin(),
                                receiveBuffer.begin()
                                    + static_cast<std::ptrdiff_t>(frameHeaderSize + header.chunkLength));

            if (end) {
                if (receivePayload.size() != receiveExpected) {
                    resetReceiveStateLocked();
                    throw std::runtime_error("KCLink: message ended before its announced size");
                }
                if (receivePayload.size() < envelopeSize) {
                    abortLocked();
                    throw std::runtime_error("KCLink: message is missing its envelope");
                }

                const MessageKind kind = messageKind(receivePayload[0]);
                const RequestId id = readU64LE(receivePayload.data() + 1);
                std::vector<std::uint8_t> payload(receivePayload.begin() + envelopeSize,
                                                  receivePayload.end());
                message = Message(std::move(payload));
                message.setMetadata(kind, id);
                resetReceiveStateLocked();
                return ReceiveStatus::Message;
            }
        }

        if (peerEof) {
            resetReceiveStateLocked();
            return ReceiveStatus::PeerLost;
        }

        return ReceiveStatus::WouldBlock;
    }

}
