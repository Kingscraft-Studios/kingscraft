#pragma once

#ifndef KCLINK_INTERNAL_COMPILATION
#error "KCLink internal header: not part of the public API"
#endif

#include <KCLink/Message.hpp>

#include <cstddef>
#include <cstdint>

namespace kc::link::detail {

    enum class ReceiveStatus {
        Message,
        GracefulClose,
        PeerLost,
        WouldBlock
    };

    constexpr std::size_t maxChunkSize = 16U * 1024U * 1024U;
    constexpr std::size_t frameHeaderSize = 13;
    constexpr std::uint64_t defaultMaxMessageSize = 1024ULL * 1024ULL * 1024ULL;

    constexpr std::uint8_t flagStart = 0x01;
    constexpr std::uint8_t flagEnd = 0x02;
    constexpr std::uint8_t flagDisconnect = 0x04;

    // Logical messages carry a small envelope ahead of the application
    // payload. It is part of the chunked byte stream, so it is reassembled
    // with the payload and stripped once the full message has arrived.
    constexpr std::size_t envelopeSize = 9;
    constexpr std::uint8_t envelopeOneWay = 0;
    constexpr std::uint8_t envelopeRequest = 1;
    constexpr std::uint8_t envelopeResponse = 2;

    void encodeEnvelope(std::uint8_t* destination, std::uint8_t kind,
                        std::uint64_t requestId) noexcept;

    struct FrameHeader {
        std::uint32_t chunkLength = 0;
        std::uint8_t flags = 0;
        std::uint64_t totalLength = 0;
    };

    void encodeFrameHeader(std::uint8_t* destination, std::uint8_t flags,
                           std::size_t chunkLength, std::uint64_t totalLength) noexcept;
    FrameHeader decodeFrameHeader(const std::uint8_t* source) noexcept;

}
