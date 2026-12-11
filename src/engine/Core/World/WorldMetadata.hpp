#pragma once

#include "common/Versions.hpp"
#include "engine/Core/Config/Attributes.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <string>

namespace kc::engine {

    // Everything about the world and the player that must survive a restart.
    //
    // Stored in world/world.kcw as an explicit little-endian binary record; the
    // layout lives in WorldMetadataSerializer. There is no migration pipeline
    // yet, so a reader refuses a file whose magic or WORLD_FORMAT_VERSION does
    // not match.
    //
    // Terrain shape, sea level and solid threshold are NOT stored here: they are
    // generator constants compiled into the engine. The seed below is the only
    // world-specific generator input. The version fields are provenance stamps
    // so an old world can be detected (and later migrated) instead of silently
    // misread.
    struct WorldMetadata {
        std::int64_t seed = 1337;            // drives deterministic terrain generation

        std::uint32_t generatorVersion = common::Versions::GENERATOR_VERSION;
        std::uint32_t registryVersion = common::Versions::REGISTRY_VERSION;  // all registries
        std::string engineVersion = common::Versions::ENGINE_VERSION;

        // Default spawn sits on a sea-level beach rather than at the old y=15,
        // which is now deep underground. World::tick snaps this onto the real
        // surface as soon as the column is streamed in.
        glm::vec3 spawnPos{67.5f, 64.0f - Attributes::EYE_HEIGHT, 67.5f};
        glm::vec3 playerPos{67.5f, 64.0f - Attributes::EYE_HEIGHT, 67.5f};
        float yaw = 0.0f;                    // last camera facing
        float pitch = -35.0f;
    };

} // namespace kc::engine
