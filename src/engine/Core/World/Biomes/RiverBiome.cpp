#include "engine/Core/World/Biomes/RiverBiome.hpp"

#include "engine/Core/Blocks/Blocks.hpp"

namespace kc::engine {
    RiverBiome::RiverBiome(const std::string& name) : Biome(name) {}

    SurfaceLayers RiverBiome::resolveSurface(
        const BiomeChunkContext& /*chunk*/,
        int /*worldX*/, int /*worldZ*/, int /*worldTopY*/,
        float dither, const Climate& /*climate*/,
        const ClimateWeights& /*weights*/) const
    {
        switch (surfaceMaterial(dither)) {
            case SurfaceMaterial::Gravel:
                return {Blocks::GRAVEL, Blocks::DIRT, 1};
        }
        return {Blocks::GRAVEL, Blocks::DIRT, 1};
    }
}
