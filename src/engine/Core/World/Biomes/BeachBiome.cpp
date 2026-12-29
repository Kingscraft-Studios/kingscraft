#include "engine/Core/World/Biomes/BeachBiome.hpp"

#include "engine/Core/Blocks/Blocks.hpp"

namespace kc::engine {
    BeachBiome::BeachBiome(const std::string& name) : Biome(name) {}

    SurfaceLayers BeachBiome::resolveSurface(
        const BiomeChunkContext& /*chunk*/,
        int /*worldX*/, int /*worldZ*/, int /*worldTopY*/,
        float dither, const Climate& /*climate*/,
        const ClimateWeights& /*weights*/) const
    {
        switch (surfaceMaterial(dither)) {
            case SurfaceMaterial::Sand:
                return {Blocks::SAND, Blocks::SANDSTONE, 3};
        }
        return {Blocks::SAND, Blocks::SANDSTONE, 3};
    }
}