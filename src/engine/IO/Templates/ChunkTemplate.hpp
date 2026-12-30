#pragma once

#include "engine/IO/Templates/IOTemplateBase.hpp"
#include "engine/IO/Serializer/ChunkSerializer.hpp"
#include "engine/Util/StringUtils.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace kc::engine {
    class DiskLayer;

    class ChunkTemplate final : public IOTemplateBase {
    public:
        explicit ChunkTemplate(DiskLayer& disk) : IOTemplateBase(disk) {}

        ChunkData load(int gridX, int gridZ) {
            auto path = buildPath(gridX, gridZ);
            auto fileData = readBytes(path);
            if (!fileData) return {};

            // Deserialize
            return ChunkSerializer::deserialize(*fileData);
        }

        void save(int gridX, int gridZ, const std::vector<const Block*>& data,
                  const std::vector<std::string>& biomeIdentifiers) {
            auto path = buildPath(gridX, gridZ);

            // Serialize the block-name palette and required per-column biome identifiers.
            auto formatted = ChunkSerializer::serialize(data, biomeIdentifiers);

            // Save to Disk
            writeBytes(path, std::vector<char>(formatted.begin(), formatted.end()));
        }

    private:
        static std::string buildPath(int gridX, int gridZ) {
            return StringUtils::build("world/chunks/{}_{}.txt", gridX, gridZ);
        }
    };
}
