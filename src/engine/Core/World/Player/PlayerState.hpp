#pragma once

#include "engine/Core/Config/Attributes.hpp"

#include <glm/glm.hpp>

namespace kc::engine {

    // Authoritative snapshot of the player's logical state.
    //
    // Camera is a derived view of this struct: bodyPos drives the eye position
    // and yaw/pitch drive the facing. Player keeps the two in sync through
    // syncCameraFromState() / syncStateFromCamera().
    //
    // Only spawnPos, bodyPos, yaw and pitch are persisted (via WorldMetadata);
    // the remaining fields are runtime state and reset on load/respawn.
    struct PlayerState {
        glm::vec3 bodyPos{0.0f};
        glm::vec3 spawnPos{67.5f, 15.0f - Attributes::EYE_HEIGHT, 67.5f};
        float yaw = 0.0f;
        float pitch = -35.0f;
        float velocityY = 0.0f;
        bool dead = false;
        bool flying = false;
        bool cursorCaptured = false;
        float respawnGrace = 0.0f;
        bool spawnPending = true;
    };

} // namespace kc::engine
