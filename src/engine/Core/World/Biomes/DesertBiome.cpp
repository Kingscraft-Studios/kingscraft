#include "engine/Core/World/Biomes/DesertBiome.hpp"

#include "engine/Core/Blocks/Blocks.hpp"

namespace kc::engine {
    DesertBiome::DesertBiome() {
        layers = {
            {Blocks::SAND,       2}, // surface dunes
            {Blocks::SANDSTONE,  0}, // fill to bottom
        };
    }
}