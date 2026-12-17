#pragma once
#include "engine/Core/Blocks/Block.hpp"

namespace kc::engine {
    // Shared base for fluid blocks. Holds the defaults every fluid needs so
    // future fluids can inherit them and override only what makes them unique.
    class FluidBlock : public Block {
    public:
        using Block::Block;

        AABB setCollisionBox() const override { return AABB(glm::vec3(0.0f), glm::vec3(0.0f)); }
        bool isSolid() const override { return false; }
        bool isTransparent() const override { return true; }
        bool isLiquid() const override { return true; }
        bool isReplaceable() const override { return true; }
        float getHardness() const override { return 0.0f; }
    };
}
