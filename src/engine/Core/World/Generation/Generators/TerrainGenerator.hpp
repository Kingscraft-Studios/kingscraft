#pragma once

#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/World/Biomes/Biome.hpp"
#include "engine/Core/World/Biomes/Biomes.hpp"
#include "engine/Core/World/Generation/Generators/HomelandsNoise.hpp"
#include "engine/Core/World/Biomes/ClimateBiomeProvider.hpp"
#include "engine/Core/World/Generation/ITerrainGenerator.hpp"
#include "engine/Core/Config/TerrainGenSettings.hpp"
#include "engine/Core/World/Chunk/BlockGrid.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <utility>
#include <vector>

namespace kc::engine {

    // Vanilla-shaped generator for the Homelands.
    //
    // The heightfield comes from HomelandsNoise, a node-for-node transcription of
    // Minecraft 26.3's NoiseRouterData overworld router with the cave, vein and
    // structure terms removed (see HomelandsNoise.hpp). Two properties of that
    // graph drive the whole design:
    //
    //  1. With no cave/vein terms in final_density, density is monotonic in y for
    //     a fixed column: it crosses zero exactly once. So a column is fully
    //     described by a single y -- the terrain height -- instead of 384
    //     independent samples, and the whole chunk is O(columns log height), not
    //     O(volume). Caves, when they land, break this and the fill has to sample
    //     per block. columnTop() leans on it directly to bisect for the crossing.
    //  2. That makes water a fill rather than a feature: air above the terrain
    //     height and below sea level becomes water (the top water block is
    //     sea - 1, so the visible surface sits at sea level). This is exactly
    //     vanilla's behaviour for the overworld, because overworld.json declares
    //     no aquifer_density_functions and so relies on the sea-level fallback
    //     aquifer. Caves and the real Aquifer (lava below y -54/drowned caves) are
    //     deferred.
    //
    // Rivers are part of the density field: folded ridges lower the terrain
    // through the same spline that forms the coast and ocean floor. Water is
    // still one global fill below sea level, so channels join oceans without a
    // separate water height or a post-density trench.
    //
    // Surface blocks follow material_rule/overworld.json, restricted to the
    // biomes this project ships. See the .cpp comments for the rule names.
    class DefaultTerrainGenerator : public ITerrainGenerator {
    public:
        DefaultTerrainGenerator() = default;

        static std::pair<int, int> waterFillRange(int topLocal, int seaLocal, int height) {
            return {std::max(0, topLocal + 1), std::clamp(seaLocal, 0, height)};
        }

        void initialize(const WorldMetadata& metadata) override {
            // Start from the default terrain settings (including sea level 63)
            // and take the world-specific seed from metadata. applySettings()
            // can override the exposed shape and water-level settings later.
            TerrainGenSettings settings;
            settings.seed = metadata.seed;

            // Exclusive: reseed() rebuilds noise_ and biomes_, so it must not
            // overlap any generation still reading them.
            std::unique_lock<std::shared_mutex> lock(mutex_);
            reseed(settings);
        }

        void applySettings(const TerrainGenSettings& settings) override {
            // Exclusive: reseed() rebuilds noise_ and biomes_, so it must not
            // overlap any generation still reading them.
            std::unique_lock<std::shared_mutex> lock(mutex_);
            reseed(settings);
        }

        // Resolved once per call: the biome provider is a view onto the same
        // HomelandsNoise the heightfield uses, so the biome map and the
        // heightfield cannot drift apart.
        const BiomeProvider& getBiomeProvider() const { return *biomes_; }

        // World Y of the top solid block in this column, or unknownSurfaceY for
        // a column with no solid cell at all.
        //
        // Exposed because biome selection is height-aware, so any caller asking
        // "which biome is here?" has to offer a height or it gets the weaker
        // climate-only answer. Costs one density scan (~10-20 samples), the same
        // one generateBlocks() already does per column.
        //
        // This includes optional lake shaping; rivers are already represented in
        // the density graph's surface.
        int getSurfaceY(int worldX, int worldZ) const {
            std::shared_lock<std::shared_mutex> lock(mutex_);
            const int topLimit = HomelandsNoise::height - 1;
            const int local = columnTop(worldX, worldZ, topLimit, settings_.solidThreshold);
            if (local < 0) return unknownSurfaceY;
            return noise_->carveWaterTop(worldX, worldZ, local, seaLocalY()) + HomelandsNoise::minY;
        }

        // The biome the terrain at this column was actually built with. Preferred
        // over BiomeProvider::getBiomeForColumn directly so the caller cannot
        // pair a height from one moment with settings from another.
        RegistryKey<Biome> getBiomeAt(int worldX, int worldZ) const {
            std::shared_lock<std::shared_mutex> lock(mutex_);
            const int topLimit = HomelandsNoise::height - 1;
            const int local = columnTop(worldX, worldZ, topLimit, settings_.solidThreshold);
            const int sea = seaWorldY();
            if (local < 0) {
                // Open water with no solid cell anywhere in the column: no height
                // to offer, so biomeFor uses the climate-only answer.
                return biomes_->biomeFor(biomes_->climateAt(worldX, worldZ),
                                         unknownSurfaceY, unknownSurfaceY, sea);
            }
            const int naturalY = local + HomelandsNoise::minY;
            const int seaLocal = sea - HomelandsNoise::minY;
            const int carved = noise_->carveWaterTop(worldX, worldZ, local, seaLocal);
            const int surfaceY = carved + HomelandsNoise::minY;
            const bool lakeWater = noise_->isCarvedLakeWater(local, carved, seaLocal);
            return biomes_->biomeFor(biomes_->climateAt(worldX, worldZ, naturalY), naturalY,
                                     surfaceY, sea, lakeWater);
        }

        std::shared_ptr<BlockGrid> generateBlocksGrid(int gridX, int gridZ, int chunkSize, int height) override {
            auto v = generateBlocks(gridX, gridZ, chunkSize, height);
            return BlockGrid::fromVector(v, chunkSize, height);
        }

        std::vector<uint64_t> generateBlocks(int gridX, int gridZ, int chunkSize, int height) override {
            // Shared, not exclusive. Several chunk-generation threads call this
            // at once, and the whole reason this lock exists is to stop
            // applySettings() from swapping the noise out from under a
            // generation. Nothing here writes: settings_, noise_ and biomes_
            // are only read, DensityGraph's memo cache is thread_local (see
            // DensityGraph.hpp), and the block registry is read under its own
            // shared_mutex. So readers do not need to exclude each other.
            std::shared_lock<std::shared_mutex> lock(mutex_);

            // Local y 0 is the bottom of the world, so a world Y of `sea` sits at
            // local y = sea - minY. minY/maxY are already world Y bounds, so the
            // clamp range is [minY, maxY - 1]; the water table itself is
            // just a fill, so clamping it into the world is enough.
            const int sea = seaWorldY();
            const int seaLocal = seaLocalY();
            // Terrain is not capped at sea level: anything above it is simply
            // land, and that is how mountains get above the water.
            const int topLimit = height - 1;

            // Layout must match Chunk::getBlock:
            //   blocks[(y * chunkSize + z) * chunkSize + x]
            std::vector<uint64_t> blocks(
                static_cast<size_t>(chunkSize) * height * chunkSize, 0);

            // Cell encodings for the two blocks this function writes outside the
            // biome path. Blocks carry their encoding as a field assigned during
            // the registry identity pass, so this is an O(1) read with no
            // getShared() round trip, reverse scan, or "not registered yet"
            // collapse to 0 (air).
            const Block* stoneBlock = Blocks::STONE;
            const Block* waterBlock = Blocks::WATER;
            const uint64_t stoneId = stoneBlock ? stoneBlock->getEncodedId() : 0;
            const uint64_t waterId = waterBlock ? waterBlock->getEncodedId() : 0;
            const float solid = settings_.solidThreshold;

            BiomeChunkContext ctx;
            ctx.chunkSize = chunkSize;
            ctx.height = height;
            ctx.seaLevel = sea;
            ctx.minWorldY = HomelandsNoise::minY;

            // Biome cache to avoid repeated getShared calls
            struct BiomeSlot {
                uint64_t encoded = 0;
                std::shared_ptr<Biome> ref;
            };
            BiomeSlot biomeSlots[8];
            int biomeSlotCount = 0;
            const auto resolveBiome = [&](const RegistryKey<Biome>& key) -> const Biome* {
                for (int i = 0; i < biomeSlotCount; ++i) {
                    if (biomeSlots[i].encoded == key.getEncoded()) {
                        return biomeSlots[i].ref.get();
                    }
                }
                auto ref = Registry<Biome>::getRegistry().getShared(key.getEncoded());
                if (!ref) return nullptr;
                if (biomeSlotCount < 8) {
                    biomeSlots[biomeSlotCount++] = BiomeSlot{key.getEncoded(), ref};
                    return ref.get();
                }
                return ref.get();
            };
            const auto fillPlainStone = [&](int x, int z, int top, uint64_t stoneId) {
                for (int y = 0; y <= top; ++y) {
                    blocks[(static_cast<size_t>(y) * chunkSize + z) * chunkSize + x] = stoneId;
                }
            };

            // Column-major on purpose
            for (int x = 0; x < chunkSize; ++x) {
                const int wx = gridX * chunkSize + x;
                for (int z = 0; z < chunkSize; ++z) {
                    const int wz = gridZ * chunkSize + z;

                    // The density graph already includes the river valley. Keep
                    // the natural top separate from the optional lake carve:
                    //
                    //   naturalTop  what the density graph drew, including the
                    //               shared folded-ridge river and ocean shapes.
                    //   top         what the column is BUILT at after optional
                    //               lake shaping. Surface materials and fill use it.
                    //
                    const int naturalTop = columnTop(wx, wz, topLimit, solid);
                    const int top = noise_->carveWaterTop(wx, wz, naturalTop, seaLocal);
                    if (top >= 0) {
                        const float surfaceNoise = noise_->sampleSurfaceNoise(wx, wz);
                        const int surfaceY = top + HomelandsNoise::minY;
                        const int naturalY = naturalTop + HomelandsNoise::minY;
                        const kc::engine::Climate climate = biomes_->climateAt(wx, wz, naturalY);
                        const bool lakeWater =
                            noise_->isCarvedLakeWater(naturalTop, top, seaLocal);
                        const auto biomeKey =
                            biomes_->biomeFor(climate, naturalY, surfaceY, sea, lakeWater);
                        if (const Biome* biome = resolveBiome(biomeKey)) {
                            biome->postGenerateColumn(ctx, x, z, wx, wz, top, top + HomelandsNoise::minY, surfaceNoise, climate, ClimateWeights{climate.desert, climate.grassland, climate.forest, climate.mountain}, blocks);
                        } else {
                            fillPlainStone(x, z, top, stoneId);
                        }
                    }

                    // Every empty voxel below the global sea plane is water.
                    // This is the same fill for rivers, lakes, and oceans; the
                    // top water block is sea - 1, so the visible plane is sea.
                    const auto [waterBegin, waterEnd] = waterFillRange(top, seaLocal, height);
                    for (int y = waterBegin; y < waterEnd; ++y) {
                        blocks[(static_cast<size_t>(y) * chunkSize + z) * chunkSize + x] = waterId;
                    }
                }
            }
            return blocks;
        }

        // World Y of the top solid block at a column, or a
        // value below the world when the column is open water all the way down.
        //
        // Rivers already shape the density field; optional lake shaping is
        // reflected in this result. SpawnFinder owns the search policy.
        int spawnSurfaceY(int worldX, int worldZ) const override {
            std::shared_lock<std::shared_mutex> lock(mutex_);
            const int topLimit = HomelandsNoise::height - 1;
            const int local = columnTop(worldX, worldZ, topLimit, settings_.solidThreshold);
            if (local < 0) return HomelandsNoise::minY - 1;
            return noise_->carveWaterTop(worldX, worldZ, local, seaLocalY()) + HomelandsNoise::minY;
        }

        int spawnSeaLevel() const override {
            std::shared_lock<std::shared_mutex> lock(mutex_);
            return seaWorldY();
        }


    private:
        // The water table, clamped into the world. Both forms live here so the
        // carve, the fill and the biome queries cannot end up comparing against
        // two different sea levels after a settings load clamps one of them.
        int seaWorldY() const {
            return std::clamp(settings_.seaLevel, HomelandsNoise::minY, HomelandsNoise::maxY - 1);
        }
        int seaLocalY() const { return seaWorldY() - HomelandsNoise::minY; }

        void reseed(const TerrainGenSettings& settings) {
            settings_ = settings;
            // The shape dials are baked into the spline knots here, so they only
            // need reading when the generator is rebuilt -- not per column.
            noise_ = std::make_unique<HomelandsNoise>(settings.seed, settings.shape);
            biomes_ = std::make_unique<ClimateBiomeProvider>(*noise_);
        }

        // Highest local y whose final density exceeds `solid`, or -1 for a column
        // with no solid cell at all (open ocean).
        //
        // Fast path: walk DOWN from the router's own chunk_surface_level. Walking
        // consecutive y matters a lot -- DensityGraph memoises y-invariant nodes
        // per column, so a downward walk computes the whole 3D chain once per
        // block and reuses every 2D node, whereas any scheme that samples y out of
        // order pays full price for every sample. Bisecting instead is ~7x slower
        // for exactly this reason.
        //
        // But chunk_surface_level is only a smoothed ESTIMATE: findTopSurface
        // walks in 8-block steps and interpolated() then spreads it over a 16x1
        // cell, so it is not an upper bound. Measured against a brute-force
        // crossing of final_density over 6241 columns it sat below the true
        // surface by a p99 of +30 blocks and a worst case of +79. A pure scan
        // therefore silently flattened ~25% of all columns down to wherever it
        // started, and because the estimate is smooth those errors are spatially
        // correlated, so it shaved broad plateaus off hillsides instead of
        // scattering single blocks.
        //
        // The fix: if the very first sample is already solid, the estimate was
        // below the surface, so bisect for the real crossing. ~75% of columns
        // still take the cheap walk and the rest pay ~11 extra samples. Measured
        // residual error 24.8% -> 0.02% of columns (worst 79 -> 27 blocks; the
        // remainder are the 0.3% of columns whose density is non-monotonic).
        //
        // The old validation missed the original bug because it compared
        // findTopSurface against a brute force of its OWN input field rather than
        // of final_density; that pair is self-consistent by construction.
        //
        // scanMargin is now only a performance hint -- correctness comes from the
        // bisection fallback -- so its exact value no longer has to be a bound.
        static constexpr int scanMargin = 16;

        int columnTop(int wx, int wz, int topLimit, float solid) const {
            const auto isSolid = [&](int localY) {
                return noise_->sampleFinalDensity(wx, localY + HomelandsNoise::minY, wz) > solid;
            };

            const int surface = static_cast<int>(std::floor(noise_->sampleChunkSurfaceLevel(wx, wz)));
            const int start = std::clamp(surface - HomelandsNoise::minY + scanMargin, 0, topLimit);

            // Fast path. isSolid(start) false means the estimate is at or above the
            // surface, so the true top is somewhere at or below it.
            if (!isSolid(start)) {
                for (int y = start; y >= 0; --y) {
                    if (isSolid(y)) return y;
                }
                return -1; // genuinely no solid cell in this column (open ocean)
            }

            // The estimate was below the surface. Density is monotonic in y with no
            // caves, so bisect for the crossing: ~log2(height) samples regardless of
            // how far off the estimate was.
            if (!isSolid(0)) return -1;
            int lo = 0;
            int hi = topLimit;
            while (hi - lo > 1) {
                const int mid = lo + (hi - lo) / 2;
                if (isSolid(mid)) lo = mid; else hi = mid;
            }
            return lo;
        }

        // Visual surface decisions moved to Biome::postGenerateColumn. Water
        // biome identity and its surface material also resolve there through the
        // shared climate classifier: submerged continental coasts use ocean,
        // while enclosed lakes and wet ridge channels use river.
        //
        // What stays here is the water *fill* above, because it is a density
        // property rather than a surface one. It deliberately does not consult
        // the biome: Vanilla's overworld declares no aquifer_density_functions,
        // so the sea-level fallback aquifer fills every non-solid cell at or
        // below sea level regardless of which biome won the argmax. Coupling it
        // to the biome would be actively wrong here, because the climate-only
        // ClimateBiomeProvider::biomeFor overload -- the one used whenever
        // surfaceY is unknown -- never returns OCEAN, and would leave dry holes
        // wherever a caller took that path.

        TerrainGenSettings settings_;
        std::unique_ptr<HomelandsNoise> noise_;
        std::unique_ptr<ClimateBiomeProvider> biomes_;
        // A reader-writer lock, not a plain mutex. Generation is the long pole
        // (tens of milliseconds per chunk) and it only reads, so shared_lock
        // lets the chunk threads run concurrently while applySettings() still
        // gets exclusive access to swap the terrain out safely.
        // Mutable because the biome/surface queries are const: they only read
        // settings_ and noise_, but they still have to join the same lock so they
        // cannot observe a half-applied reseed.
        mutable std::shared_mutex mutex_;
    };

} // namespace kc::engine
