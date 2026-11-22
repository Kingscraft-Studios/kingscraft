#pragma once

#ifndef KCLINK_INTERNAL_COMPILATION
#error "KCLink internal header: not part of the public API"
#endif

#include "internal/RequestRegistry.hpp"
#include "internal/Unix/Framing.hpp"
#include "internal/Unix/UniqueFd.hpp"
#include "internal/WakeTarget.hpp"

#include <KCLink/Message.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <sys/types.h>
#include <vector>

namespace kc::link::detail {

    struct ConnectionCore {
        explicit ConnectionCore(UniqueFd socket) noexcept;

        int handle() const noexcept;
        bool isOpen() const noexcept;
        pid_t peerProcessId() const;

        // Set by EventLoop when this connection is watched. Lets a send from
        // another thread wake the loop so pending writes are flushed.
        void attachWakeTarget(WeakWakeTarget target) noexcept;

        std::shared_ptr<RequestRegistry> requestRegistry() const noexcept;

        bool hasPendingWrite() const noexcept;
        bool flushPendingWrite();
        bool consumeCloseAfterFlush() noexcept;

        // Routes a Response to the matching pending request callback. Returns
        // false for stale or cancelled ids.
        bool handleResponse(const Message& message);
        void clearPendingRequests() noexcept;

        void sendMessage(const Message& message);
        void sendResponse(RequestId id, const Message& message);

        void beginMessage(std::uint64_t totalPayloadSize);
        void appendChunk(std::span<const std::uint8_t> chunk);
        void endMessage();
        bool isSendingMessage() const noexcept;

        void setMaxMessageSize(std::uint64_t size) noexcept;
        std::uint64_t maxMessageSize() const noexcept;

        void disconnect();
        void abort() noexcept;
        ReceiveStatus tryReceive(Message& message);

    private:
        mutable std::mutex mutex;

        UniqueFd socket;

        std::vector<std::uint8_t> receiveBuffer;
        std::vector<std::uint8_t> receivePayload;
        std::uint64_t receiveExpected = 0;
        bool receiving = false;
        bool peerEof = false;

        std::uint64_t sendExpected = 0;
        std::uint64_t sendWritten = 0;
        bool sending = false;

        std::uint64_t maxLogicalMessageSize = defaultMaxMessageSize;

        std::vector<std::uint8_t> pendingSend;
        std::size_t pendingOffset = 0;
        bool closeAfterFlush = false;

        WeakWakeTarget wakeTarget;
        std::shared_ptr<RequestRegistry> requests =
            std::make_shared<RequestRegistry>();

        bool hasPendingWriteLocked() const noexcept;
        void wakeLoop() const noexcept;
        void writeFrameLocked(std::uint8_t flags, std::uint64_t totalLength,
                              const std::uint8_t* data, std::size_t size);
        void queueBytesLocked(const std::uint8_t* data, std::size_t size);
        bool flushLocked();
        void resetReceiveStateLocked() noexcept;
        void abortLocked() noexcept;
        void sendWithMetadataLocked(MessageKind kind, RequestId id,
                                    const Message& message);
    };

}
