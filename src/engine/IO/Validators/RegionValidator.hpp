#pragma once

#include "common/Versions.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace kc::engine {
    class RegionValidator {
    public:
        static bool isHeaderValid(const char* magic, std::size_t magicSize,
                                  std::uint16_t version) noexcept {
            return magic && magicSize == sizeof(common::Magics::REGION_MAGIC) &&
                   std::memcmp(magic, common::Magics::REGION_MAGIC, magicSize) == 0 &&
                   version == common::Versions::REGION_FORMAT_VERSION;
        }
    };
}