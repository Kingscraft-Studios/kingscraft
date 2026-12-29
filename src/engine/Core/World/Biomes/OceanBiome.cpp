#include "engine/Core/World/Biomes/OceanBiome.hpp"

#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/World/Biomes/BiomeProvider.hpp"

namespace kc::engine {
    OceanBiome::OceanBiome(const std::string& name) : Biome(name) {}

    SurfaceLayers OceanBiome::resolveSurface(
        const BiomeChunkContext& /*chunk*/,
        int /*worldX*/, int /*worldZ*/, int /*worldTopY*/,
        float /*dither*/, const Climate& climate,
        const ClimateWeights& /*weights*/) const
    {
        if (floorMaterial(climate.temperature) == FloorMaterial::Sand) {
            return {Blocks::SAND, Blocks::SANDSTONE, 2};
        }
        return {Blocks::GRAVEL, Blocks::DIRT, 2};
    }
}