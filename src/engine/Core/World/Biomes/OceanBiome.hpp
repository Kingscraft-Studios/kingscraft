#pragma once
#include "engine/Core/World/Biomes/Biome.hpp"

namespace kc::engine {
    // The label for "below the waterline".
    //
    // Every submerged column used to be claimed by a land biome, because the
    // climate weights have no way to express "underwater": over the measured
    // region all 27173 submerged columns were labelled, 24396 of them
    // grasslands. Vanilla settles it the same way -- ocean is chosen on depth
    // before any climate parameter is consulted.
    //
    // Minecraft uses sand for warm/lukewarm ocean floors and gravel for other
    // ocean floors, with the biome's default material below the exposed layer.
    // This engine has one ocean biome, so its shared temperature field selects
    // between those surface outcomes.
    class OceanBiome : public Biome {
    public:
        enum class FloorMaterial { Gravel, Sand };

        explicit OceanBiome(const std::string& name);

        static constexpr FloorMaterial floorMaterial(float temperature) {
            return temperature >= 0.2f ? FloorMaterial::Sand : FloorMaterial::Gravel;
        }

        SurfaceLayers resolveSurface(
            const BiomeChunkContext& chunk,
            int worldX, int worldZ, int worldTopY,
            float dither, const Climate& climate,
            const ClimateWeights& weights) const override;
    };
}