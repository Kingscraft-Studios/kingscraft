#pragma once
#include "engine/Core/World/Biomes/Biome.hpp"

namespace kc::engine {
    class DesertBiome : public Biome {
    public:
        explicit DesertBiome(const std::string& name);
    };
}
