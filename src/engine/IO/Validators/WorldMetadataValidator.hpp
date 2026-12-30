#pragma once

#include "common/Versions.hpp"
#include "engine/Core/World/WorldMetadata.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace kc::engine {
    class WorldMetadataValidator {
    public:
        static constexpr std::uint16_t HEADER_SIZE = 8;

        static bool isHeaderValid(const char* magic, std::size_t magicSize,
                                  std::uint16_t version,
                                  std::uint16_t headerSize) noexcept {
            return magic && magicSize == sizeof(common::Magics::WORLD_METADATA_MAGIC) &&
                   std::memcmp(magic, common::Magics::WORLD_METADATA_MAGIC, magicSize) == 0 &&
                   version == common::Versions::WORLD_FORMAT_VERSION &&
                   headerSize == HEADER_SIZE;
        }

        static bool hasCurrentVersionStamps(const WorldMetadata& metadata) noexcept {
            return metadata.generatorVersion == common::Versions::GENERATOR_VERSION &&
                   metadata.registryVersion == common::Versions::REGISTRY_VERSION &&
                   std::string_view(metadata.engineVersion) == common::Versions::ENGINE_VERSION;
        }
    };
}