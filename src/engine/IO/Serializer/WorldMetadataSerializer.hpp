#pragma once

#include "common/IO/BinaryReader.hpp"
#include "common/IO/BinaryWriter.hpp"
#include "common/Versions.hpp"
#include "engine/Core/World/WorldMetadata.hpp"
#include "engine/IO/Validators/WorldMetadataValidator.hpp"

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

namespace kc::engine {

    // Explicit little-endian codec for world/world.kcw.
    //
    // Header (common to every world file):
    //   offset 0  magic[4]              'K','C','W',0x01
    //   offset 4  worldFormatVersion u16
    //   offset 6  headerSize         u16   bytes of header, currently 8
    //
    // Payload:
    //   seed               i64
    //   generatorVersion   u32
    //   registryVersion    u32   (all registries, not just blocks)
    //   engineVersion      u32 length + UTF-8 bytes
    //   spawnPos           f32 x, y, z
    //   playerPos          f32 x, y, z
    //   yaw                f32
    //   pitch              f32
    //
    // Floats are stored as their exact IEEE-754 bit pattern (see the BinaryReader
    // and BinaryWriter f32 helpers). Trailing bytes are ignored so a future
    // version can append fields without changing how an older reader finds the
    // fields it knows about.
    class WorldMetadataSerializer {
    public:
        enum class LoadResult { Ok, NotFound, Invalid };

        struct LoadOutcome {
            LoadResult result = LoadResult::NotFound;
            WorldMetadata metadata;
        };

        static constexpr std::uint16_t HEADER_SIZE = WorldMetadataValidator::HEADER_SIZE;

        static std::vector<char> serialize(const WorldMetadata& metadata) {
            if (!WorldMetadataValidator::hasCurrentVersionStamps(metadata))
                throw std::invalid_argument("Cannot serialize world metadata with unsupported version stamps");

            std::vector<char> out;
            common::BinaryWriter writer(out);

            writer.magic(common::Magics::WORLD_METADATA_MAGIC, sizeof(common::Magics::WORLD_METADATA_MAGIC));
            writer.u16(common::Versions::WORLD_FORMAT_VERSION);
            writer.u16(HEADER_SIZE);

            writer.i64(metadata.seed);
            writer.u32(metadata.generatorVersion);
            writer.u32(metadata.registryVersion);
            writer.str(metadata.engineVersion);

            writer.f32(metadata.spawnPos.x);
            writer.f32(metadata.spawnPos.y);
            writer.f32(metadata.spawnPos.z);
            writer.f32(metadata.playerPos.x);
            writer.f32(metadata.playerPos.y);
            writer.f32(metadata.playerPos.z);
            writer.f32(metadata.yaw);
            writer.f32(metadata.pitch);

            return out;
        }

        static LoadOutcome deserialize(const std::vector<char>& data) {
            LoadOutcome outcome;
            if (data.empty()) return outcome;   // brand-new world, not an error

            auto fail = [&outcome]() -> LoadOutcome {
                outcome.result = LoadResult::Invalid;
                return outcome;
            };

            common::BinaryReader reader(data.data(), data.size());

            char magic[sizeof(common::Magics::WORLD_METADATA_MAGIC)]{};
            std::uint16_t version = 0;
            std::uint16_t headerSize = 0;
            if (!reader.bytes(magic, sizeof(magic)) || !reader.u16(version) ||
                !reader.u16(headerSize) ||
                !WorldMetadataValidator::isHeaderValid(magic, sizeof(magic), version, headerSize))
                return fail();

            WorldMetadata metadata;

            if (!reader.i64(metadata.seed)) return fail();
            if (!reader.u32(metadata.generatorVersion)) return fail();
            if (!reader.u32(metadata.registryVersion)) return fail();
            if (!reader.str(metadata.engineVersion)) return fail();

            if (!reader.f32(metadata.spawnPos.x) || !reader.f32(metadata.spawnPos.y) || !reader.f32(metadata.spawnPos.z)) {
                return fail();
            }
            if (!reader.f32(metadata.playerPos.x) || !reader.f32(metadata.playerPos.y) || !reader.f32(metadata.playerPos.z)) {
                return fail();
            }
            if (!reader.f32(metadata.yaw) || !reader.f32(metadata.pitch)) return fail();
            if (!WorldMetadataValidator::hasCurrentVersionStamps(metadata)) return fail();

            outcome.metadata = std::move(metadata);
            outcome.result = LoadResult::Ok;
            return outcome;
        }
    };

} // namespace kc::engine
