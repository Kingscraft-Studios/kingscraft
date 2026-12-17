#pragma once
#include "engine/Core/World/Biomes/Biome.hpp"

namespace kc::engine {
    class ForestBiome : public Biome {
    public:
        explicit ForestBiome(const std::string& name);
    };
}