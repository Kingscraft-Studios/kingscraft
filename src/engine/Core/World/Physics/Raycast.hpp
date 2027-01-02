#pragma once

#include <glm/glm.hpp>
#include "engine/Core/World/Chunk/Location.hpp"

namespace kc::engine {

    class World;

    struct RaycastResult {
        Location location;
        int face = 0;
        bool hit = false;
    };

    RaycastResult raycast(const glm::vec3& origin, const glm::vec3& dir,
                            float maxDist, const World& world);

}
