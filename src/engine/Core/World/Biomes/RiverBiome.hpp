#pragma once
#include "engine/Core/World/Biomes/Biome.hpp"

namespace kc::engine {
    // The river corridor: the label the carve earns.
    //
    // Unlike every other biome here this one does not read the climate at all.
    // The split that matters in a river is not hot/cold or wet/dry, it is "under
    // water or not", and that is a height the generator already knows: worldTopY
    // arrives as the BUILT (carved) top, so comparing it against seaLevel says
    // everything.
    //
    // Minecraft's default underwater floor rule uses gravel over the default
    // underwater dirt layer. Dry banks keep their surrounding land biome's
    // surface blocks.
    class RiverBiome : public Biome {
    public:
        enum class SurfaceMaterial { Gravel };

        explicit RiverBiome(const std::string& name);

        static constexpr SurfaceMaterial surfaceMaterial(float) {
            return SurfaceMaterial::Gravel;
        }

        SurfaceLayers resolveSurface(
            const BiomeChunkContext& chunk,
            int worldX, int worldZ, int worldTopY,
            float dither, const Climate& climate,
            const ClimateWeights& weights) const override;
    };
}
