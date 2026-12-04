#include "engine/Core/World/Biomes/ForestBiome.hpp"

#include "engine/Core/Blocks/Blocks.hpp"

namespace kc::engine {
    ForestBiome::ForestBiome() {
        layers = {
            {Blocks::FOREST_GRASS, 1}, // surface
            {Blocks::DIRT,         3}, // below
            {Blocks::STONE,        0}, // fill to bottom
        };
    }
}