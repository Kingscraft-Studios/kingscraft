#pragma once
#include "engine/Core/World/Biomes/Biome.hpp"

namespace kc::engine {
    class BeachBiome : public Biome {
    public:
        enum class SurfaceMaterial { Sand };

        explicit BeachBiome(const std::string& name);

        static constexpr SurfaceMaterial surfaceMaterial(float) {
            return SurfaceMaterial::Sand;
        }

        SurfaceLayers resolveSurface(
            const BiomeChunkContext& chunk,
            int worldX, int worldZ, int worldTopY,
            float dither, const Climate& climate,
            const ClimateWeights& weights) const override;
    };
}