#pragma once
#include "engine/Core/Blocks/Block.hpp"

namespace kc::engine {
    class AirBlock : public Block {
    public:
        explicit AirBlock(const std::string& name) : Block(name) {}

        AABB setCollisionBox() const override {
            return AABB(glm::vec3(0.0f), glm::vec3(0.0f));
        }

        bool isAir() const override { return true; }
        bool isSolid() const override { return false; }
        bool isReplaceable() const override { return true; }
        int getLightAbsorption() const override { return 0; }
        float getHardness() const override { return 0.0f; }
    };
}
