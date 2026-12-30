#pragma once

#include "common/Versions.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace kc::engine {
    class ChunkValidator {
    public:
        static bool isRecordHeaderValid(const char* magic, std::size_t magicSize,
                                        std::uint16_t version,
                                        std::uint16_t payloadVersion) noexcept {
            return magic && magicSize == sizeof(common::Magics::CHUNK_MAGIC) &&
                   std::memcmp(magic, common::Magics::CHUNK_MAGIC, magicSize) == 0 &&
                   version == common::Versions::CHUNK_FORMAT_VERSION &&
                   payloadVersion == common::Versions::CHUNK_FORMAT_VERSION;
        }

        static bool isPayloadHeaderValid(const char* magic, std::size_t magicSize,
                                         std::uint16_t version) noexcept {
            return magic && magicSize == sizeof(common::Magics::CHUNK_BINARY_MAGIC) &&
                   std::memcmp(magic, common::Magics::CHUNK_BINARY_MAGIC, magicSize) == 0 &&
                   version == common::Versions::CHUNK_FORMAT_VERSION;
        }
    };
}