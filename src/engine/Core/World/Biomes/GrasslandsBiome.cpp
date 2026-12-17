#include "engine/Core/World/Biomes/GrasslandsBiome.hpp"

#include "engine/Core/Blocks/Blocks.hpp"

namespace kc::engine {
    GrasslandsBiome::GrasslandsBiome(const std::string& name) : Biome(name) {
        layers = {
            {Blocks::GRASS_BLOCK, 1}, // surface
            {Blocks::DIRT,        2}, // below
            {Blocks::STONE,       0}, // fill to bottom
        };
    }
}
