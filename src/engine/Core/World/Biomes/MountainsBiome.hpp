#pragma once
#include "engine/Core/World/Biomes/Biome.hpp"

namespace kc::engine {
    class MountainsBiome : public Biome {
    public:
        MountainsBiome();
        bool useBareRock(int worldTopY, float dither, const Climate& climate) const override;
    };
}