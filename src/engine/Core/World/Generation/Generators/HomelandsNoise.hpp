#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "engine/Core/Resources/ResourceKey.hpp"
#include "engine/Core/World/Generation/Noise/BlendedNoise.hpp"
#include "engine/Core/World/Generation/Density/DensityGraph.hpp"
#include "engine/Core/World/Generation/Random/RandomSource.hpp"
#include "engine/Core/World/Generation/Random/XoroshiroRandom.hpp"
#include "engine/Core/Config/TerrainGenSettings.hpp"

namespace kc::engine {

    // Builds the no-cave overworld density graph from vanilla's NoiseRouterData.
    //
    // Every constant and knot here is transcribed from
    //   net/minecraft/world/level/levelgen/NoiseRouterData.java  (overworld router)
    //   net/minecraft/data/worldgen/TerrainProvider.java          (spline tables)
    //   data/minecraft/worldgen/noise/*.json                     (noise parameters)
    // for Minecraft 26.3. The graph is identical to vanilla's for a non-amplified,
    // legacy_random_source:false overworld with caves and structures disabled, and
    // differs from the JSON preset only in dropping `initial_density_without_jaggedness`,
    // `cave_entrances`, `badlands_pillar`, `bubble_column`, the ore
    // vein functions, and the final_density beardifier/ore-vein terms.
    //
    // The terrain shape is driven entirely by four climate noises through
    // TerrainProvider's splines:
    //   continentalness -> offset (average surface height) and factor (vertical scale)
    //   erosion         -> both of the above
    //   weirdness       -> factor, and peaks-and-valleys for jaggedness
    //   folded ridges   -> the spline values themselves
    class HomelandsNoise {
    public:
        static constexpr int minY = -64;
        static constexpr int height = 384;
        static constexpr int maxY = minY + height;  // 320 exclusive top
        static constexpr int seaLevel = 63;

        struct Rngs {
            std::unique_ptr<RandomSource> root;
            std::unique_ptr<PositionalRandomFactory> rootFactory;
        };

        // Mirrors Noises.instantiate: the world seed is turned into a positional
        // factory, and each noise is then keyed by its registry id.
        static Rngs makeRngs(int64_t worldSeed) {
            auto root = std::make_unique<XoroshiroRandom>(worldSeed);
            auto factory = root->forkPositionalFactory();
            return Rngs{std::move(root), std::move(factory)};
        }

        // Noises.instantiate seeds each noise with its ResourceKey identifier, i.e.
        // "<namespace>:" + the Noises enum name. Those names are NOT dimension
        // prefixed: Noises.SHIFT is "offset", Noises.RIDGE is "ridge" and
        // Noises.CONTINENTALNESS is "continentalness" (only the Nether entries
        // carry a "nether/" prefix). The per-octave seeds are then
        // NormalNoise.OctaveInfo.seed() == "octave_<index>".
        static NormalNoise::Parameters parameters(const std::string& id) {
            // Transcribed from data/minecraft/worldgen/noise/<id>.json.
            if (id == "offset") {
                return {0.9381732587751005, -3, 4, NormalNoise::Normalization::Enabled,
                        {1.0, 1.0, 1.0, 0.0}};
            }
            if (id == "temperature") {
                return {1.2453007926713473, -10, 6, NormalNoise::Normalization::Enabled,
                        {1.5, 0.0, 1.0, 0.0, 0.0, 0.0}};
            }
            if (id == "vegetation") {
                return {0.9494731054427978, -8, 6, NormalNoise::Normalization::Enabled,
                        {1.0, 1.0, 0.0, 0.0, 0.0, 0.0}};
            }
            if (id == "continentalness") {
                return {0.8880832896205223, -9, 9, NormalNoise::Normalization::Enabled,
                        {1.0, 1.0, 2.0, 2.0, 2.0, 1.0, 1.0, 1.0, 1.0}};
            }
            if (id == "erosion") {
                return {1.063180125160734, -9, 5, NormalNoise::Normalization::Enabled,
                        {1.0, 1.0, 0.0, 1.0, 1.0}};
            }
            if (id == "ridge") {
                return {0.9147152149950137, -7, 6, NormalNoise::Normalization::Enabled,
                        {1.0, 2.0, 1.0, 0.0, 0.0, 0.0}};
            }
            if (id == "surface") {
                // noise/surface.json: no amplitude modifiers, 3 octaves.
                return {0.9381732587751008, -6, 3, NormalNoise::Normalization::Enabled, {}};
            }
            if (id == "jagged") {
                // jagged.json sets no amplitude modifiers, so all octaves stay 1.0.
                return {1.0383104856073737, -16, 16, NormalNoise::Normalization::Enabled, {}};
            }
            if (id == "kingscraft_relief") {
                // Not a vanilla noise -- the project's own relief field, driven by
                // TerrainShape::reliefBlocks, measured in blocks of rolling hills.
                //
                // Scale: this is sampled through noise2d(..., xzScale = 0.25), so
                // one period spans 2^-firstOctave / 0.25 world blocks. firstOctave
                // -5 therefore puts the largest octave at ~128 blocks and the
                // finest at ~16 -- hills, not continents. (firstOctave -8, the
                // first attempt, gives 1024-block swells that raise the shoreline
                // instead of adding relief, which is measurably the wrong thing.)
                //
                // The falling amplitude weights keep the wide shapes dominant so
                // the result reads as hills rather than as per-block roughness.
                return {1.0f, -5, 4, NormalNoise::Normalization::Enabled,
                        {1.0f, 0.6f, 0.35f, 0.2f}};
            }
            if (id == "kingscraft_lake") {
                // Not a vanilla noise: the pond SHAPE field. Thresholded at
                // lakeOuter, the region above the threshold is the pond, so this
                // wavelength (lakeWavelength) is the pond's size, not its
                // spacing. It stays short so a pond is pond-sized rather than a
                // continent; spacing comes from kingscraft_lake_gate, which
                // raises this field's threshold wherever a pond should not exist.
                //
                // Two damped octaves: enough shape to bend the shoreline, not
                // enough high-frequency tail to fray it into tiny puddles.
                return {1.0f, -6, 2, NormalNoise::Normalization::Enabled,
                        {1.0f, 0.4f}};
            }
            if (id == "kingscraft_lake_gate") {
                // Not vanilla: the low-frequency envelope that SPACES the ponds.
                // A single thresholded field can only be many small ponds or few
                // huge ones -- the blob size is the wavelength. The gate breaks
                // that tie: the shape field above stays pond-sized, while this
                // much longer period decides WHERE ponds may form at all. Where
                // it is low a pond is scaled to nothing, so ponds arrive in loose
                // clusters with empty ground between them instead of speckling
                // the whole valley floor.
                return {1.0f, -6, 2, NormalNoise::Normalization::Enabled, {1.0f, 0.35f}};
            }
            return {1.0, 0, 1, NormalNoise::Normalization::Enabled, {}};
        }

        DensityGraph graph;
        int finalDensity = -1;
        int initialDensity = -1;
        int slopedCheese = -1;
        int offset = -1;
        int factor = -1;
        int depth = -1;
        int jaggedNoise = -1;
        int base3d = -1;
        int ridges = -1;
        int temperature = -1;
        int vegetation = -1;
        int continentalness = -1;
        int erosion = -1;
        int preliminarySurfaceLevel = -1;
        int chunkSurfaceLevel = -1;
        int surfaceNoise = -1;
        int surfaceUpperBound = -1;
        int lake = -1;
        int lakeGate = -1;
        int zero = -1;

        HomelandsNoise() = default;

        explicit HomelandsNoise(int64_t worldSeed) { build(worldSeed); }

        // The shape dials only move spline knots, so they are read once at build
        // time and baked into the graph. There is no per-sample dial lookup.
        HomelandsNoise(int64_t worldSeed, const kc::engine::TerrainShape& shape) { build(worldSeed, shape); }

        void build(int64_t worldSeed) { build(worldSeed, kc::engine::TerrainShape{}); }

        void build(int64_t worldSeed, const kc::engine::TerrainShape& shape) {
            Rngs rngs = makeRngs(worldSeed);
            buildFromFactory(*rngs.rootFactory, shape);
        }

        void buildFromFactory(const PositionalRandomFactory& rootFactory) {
            buildFromFactory(rootFactory, kc::engine::TerrainShape{});
        }

        void buildFromFactory(const PositionalRandomFactory& rootFactory, const kc::engine::TerrainShape& shape) {
            zero = graph.zero();

            // ---- registered noises ---------------------------------------
            const int shiftNoise = addNoise(rootFactory, "offset");
            const int temperatureNoise = addNoise(rootFactory, "temperature");
            const int vegetationNoise = addNoise(rootFactory, "vegetation");
            const int continentsNoise = addNoise(rootFactory, "continentalness");
            const int erosionNoise = addNoise(rootFactory, "erosion");
            const int ridgeNoise = addNoise(rootFactory, "ridge");
            const int jaggedNoise = addNoise(rootFactory, "jagged");
            // Not a vanilla noise: the tunable relief term (TerrainShape).
            const int reliefNoise = addNoise(rootFactory, "kingscraft_relief");
            // Not vanilla: the lake-footprint field (see kingscraft_lake).
            const int lakeNoise = addNoise(rootFactory, "kingscraft_lake");
            const int lakeGateNoise = addNoise(rootFactory, "kingscraft_lake_gate");

            const int shiftX = graph.shiftA(shiftNoise);
            const int shiftZ = graph.shiftB(shiftNoise);
            graph.registerFunction("shift_x", shiftX);
            graph.registerFunction("shift_z", shiftZ);

            // Relief: a plain-number rolling-hills term with no vanilla equivalent.
            //
            // Vanilla's own ruggedness term (jaggedness) is unusable as a knob --
            // its spline only produces a nonzero value when weirdness is within
            // +-0.01 AND ridges is in [0.2, 1.0], so it is a knife-edge band
            // rather than something you can dial. Measured across a 12k-block
            // sweep, moving its erosion knot changes the terrain by exactly zero.
            //
            // So this adds its own 2D field to `offset`, which is the term that
            // decides average surface height. It is added to `offset` itself and
            // not to `depth`, so preliminarySurfaceLevel sees it too and the
            // top-down scan in TerrainGenerator::columnTop still starts on air.
            //
            // Height conversion: depth = yLinearGradient(-64,320, 1.5,-1.5) +
            // offset, and that gradient falls 3.0 over 384 blocks, i.e. 0.0078125
            // per block. The surface sits where depth == 0, so one block of
            // height is 1/128 of offset. offsetPerBlock converts blocks -> offset.
            //
            // At reliefBlocks == 0 the multiplier is exactly 0.0f and add() with
            // a zero constant is the identity in IEEE-754, so the graph evaluates
            // bit-identically to vanilla.
            constexpr float offsetPerBlock = 1.0f / 128.0f;

            // BlendedNoise seeds from the factory with the literal "minecraft:terrain"
            // id, NOT from the world seed's octave names.
            {
                const std::unique_ptr<RandomSource> terrainRandom =
                    rootFactory.fromHashOf(BlendedNoise::noiseSeed);
                BlendedNoise blended = BlendedNoise::homelands();
                blended.create(*terrainRandom);
                graph.addBlended(std::move(blended));
                // addBlended() returns an index into the graph's BlendedNoise
                // storage, not a node id; blended() is what mints the node.
                base3d = graph.blended(0);
                graph.registerFunction("terrain/base_3d_noise", base3d);
            }

            // ---- 2D climate noises --------------------------------------
            temperature = graph.noise2d(shiftX, shiftZ, 0.25, temperatureNoise);
            vegetation = graph.noise2d(shiftX, shiftZ, 0.25, vegetationNoise);
            continentalness = graph.noise2d(shiftX, shiftZ, 0.25, continentsNoise);
            erosion = graph.noise2d(shiftX, shiftZ, 0.25, erosionNoise);
            ridges = graph.noise2d(shiftX, shiftZ, 0.25, ridgeNoise);
            // Folded peaks-and-valleys field. Its zero crossings form the
            // winding valley network used by both the offset spline and biome
            // selection; sampling raw ridges here would produce the wrong shape.
            const int ridgesFolded = graph.mulConst(
                graph.addConst(graph.abs(graph.addConst(graph.abs(ridges), -0.6666667f)), -0.33333334f),
                -3.0f);
            // The tunable relief field. Shifted and 0.25-scaled like the climate
            // noises so it is domain-warped by the same `offset` noise and its
            // hills bend around the continents instead of cutting across them.
            const int relief = graph.noise2d(shiftX, shiftZ, 0.25, reliefNoise);


            // Lake shape and gate, scaled like the climate fields so ponds bend
            // with the same domain warp. The shape's period (lakeWavelength)
            // is the pond SIZE -- being thresholded, the region above the
            // threshold is one pond. The gate's much longer period
            // (lakeGateWavelength) sets the SPACING; see kingscraft_lake_gate.
            const double lakeScale = 64.0 / static_cast<double>(lakeWavelength);
            lake = graph.noise2d(shiftX, shiftZ, lakeScale, lakeNoise);
            const double lakeGateScale = 64.0 / static_cast<double>(lakeGateWavelength);
            lakeGate = graph.noise2d(shiftX, shiftZ, lakeGateScale, lakeGateNoise);


            graph.registerFunction("terrain/temperature", temperature);
            graph.registerFunction("terrain/vegetation", vegetation);
            graph.registerFunction("terrain/continentalness", continentalness);
            graph.registerFunction("terrain/erosion", erosion);
            graph.registerFunction("terrain/ridges", ridges);
            graph.registerFunction("terrain/ridges_folded", ridgesFolded);

            // ---- TerrainProvider splines -------------------------------
            const CubicSpline offsetSpline = buildOffsetSpline(continentalness, erosion, ridgesFolded, shape);
            const CubicSpline factorSpline = buildFactorSpline(continentalness, erosion, vegetation, ridges);
            const CubicSpline jaggednessSpline =
                buildJaggednessSpline(continentalness, erosion, vegetation, ridges);

            // splineWithBlending(s, target) = cache(lerp(blendAlpha, target, s)) and
            // blendAlpha is a ContextBoundSampler that reads 1.0 when no Blender is
            // bound, i.e. the plain spline. Same for blendOffset (0.0) and the
            // beardifier (0.0), so all three fold away.
            offset = graph.addConst(graph.spline(graph.addSpline(offsetSpline)), -0.50375f);

            // Relief rides on top of the spline offset. Negated because the
            // surface sits where depth == 0 and depth RISES with offset, so
            // adding a positive offset term would sink the terrain.
            const int reliefTerm = graph.mulConst(relief, -shape.reliefBlocks * offsetPerBlock);
            offset = graph.add(offset, reliefTerm);
            graph.registerFunction("kingscraft_relief", relief);

            factor = graph.spline(graph.addSpline(factorSpline));
            depth = offsetToDepth(offset);

            const int unscaledJaggedness = graph.spline(graph.addSpline(jaggednessSpline));
            // NoiseRouterData uses DensityFunctions.noise(jagged, 1500.0, 0.0),
            // i.e. NoiseFunction(jagged, xzScale=1500, yScale=0, shift=0,0,0).
            // That is the UNSHIFTED sampler, so it is *not* the 0.25-scale
            // shiftedNoise2d form the climate noises use. The 1500 factor is
            // combined with the noise's own firstOctave=-16 (period 65536) to give
            // a ~43-block jaggedness wavelength.
            const int zero = graph.constant(0.0f);
            const int jaggedScaled = graph.noise2d(zero, zero, 1500.0, jaggedNoise);
            const int halfJagged = graph.halfNegative(jaggedScaled);
            const int jaggedness = graph.mul(unscaledJaggedness, halfJagged);
            graph.registerFunction("terrain/jaggedness", jaggedness);
            this->jaggedNoise = jaggedScaled;

            // initialDensity = noiseGradientDensity(factor, depth + jaggedness)
            const int unscaledDensity = graph.mul(graph.add(depth, jaggedness), factor);
            initialDensity = graph.mulConst(graph.quarterNegative(unscaledDensity), 4.0f);

            // slopedCheese = initialDensity + base_3d_noise
            slopedCheese = graph.add(initialDensity, graph.function("terrain/base_3d_noise"));
            graph.registerFunction("terrain/initial_density", initialDensity);
            graph.registerFunction("terrain/sloped_cheese", slopedCheese);
            graph.registerFunction("terrain/density", depth);
            graph.registerFunction("terrain/factor", factor);
            graph.registerFunction("terrain/offset", offset);

            // ---- final density ------------------------------------------
            // Vanilla: min(postProcess(slideDensity(caves), 4, 8), noodle) + beardifier
            // where caves = rangeChoice(slopedCheese, -1e6, 1.5625, surfaceWithEntrances,
            // underground(...)). Caves are deferred, so the rangeChoice collapses to
            // slopedCheese itself; the noodle/vein min and the beardifier add are the
            // ore/structure layer and are also skipped.
            finalDensity = postProcess(slideDensity(slopedCheese), 4, 8);
            graph.registerFunction("terrain/final_density", finalDensity);

            // ---- top surface -------------------------------------------
            preliminarySurfaceLevel = buildPreliminarySurfaceLevel(offset, factor);
            chunkSurfaceLevel = graph.interpolated(preliminarySurfaceLevel, 16, 1);
            const int surfaceNoiseId = addNoise(rootFactory, "surface");
            // MaterialRules' 2D noise conditions sample raw world X/Z; keep the
            // noise-table index separate from the graph node index.
            surfaceNoise = graph.noise2d(zero, zero, 1.0, surfaceNoiseId);
            graph.registerFunction("terrain/preliminary_surface_level", preliminarySurfaceLevel);
            graph.registerFunction("terrain/chunk_surface_level", chunkSurfaceLevel);
            graph.registerFunction("terrain/surface_noise", surfaceNoise);

            // The graph is complete, so this must come LAST: computePurity()
            // sizes its per-node flags to the current node count, and eval()
            // reads those flags by node id. Calling it earlier would leave the
            // surface nodes above the end of the vector.
            //
            // Working out which nodes ignore y is what lets eval() memoise them
            // for a whole column instead of re-deriving them per y.
            graph.computePurity();
        }

        float sampleFinalDensity(int x, int y, int z) const { return graph.eval(finalDensity, x, y, z); }
        float sampleInitialDensity(int x, int y, int z) const { return graph.eval(initialDensity, x, y, z); }
        float sampleSlopedCheese(int x, int y, int z) const { return graph.eval(slopedCheese, x, y, z); }
        float sampleOffset(int x, int z) const { return graph.eval(offset, x, 0, z); }
        float sampleFactor(int x, int z) const { return graph.eval(factor, x, 0, z); }
        float sampleTemperature(int x, int z) const { return graph.eval(temperature, x, 0, z); }
        float sampleVegetation(int x, int z) const { return graph.eval(vegetation, x, 0, z); }
        float sampleContinentalness(int x, int z) const { return graph.eval(continentalness, x, 0, z); }
        float sampleErosion(int x, int z) const { return graph.eval(erosion, x, 0, z); }
        float sampleRidges(int x, int z) const { return graph.eval(ridges, x, 0, z); }
        float sampleRidgesFolded(int x, int z) const {
            const float absRidge = std::fabs(sampleRidges(x, z));
            return (std::fabs(absRidge - 0.6666667f) - 0.33333334f) * -3.0f;
        }
        float sampleChunkSurfaceLevel(int x, int z) const { return graph.eval(chunkSurfaceLevel, x, 0, z); }

        // Distance-based mask around the shared ridge zero contour, normalised
        // to a fixed biome half-width in blocks.
        float sampleRiverMask(int x, int z) const {
            constexpr int stencil = 4;
            const float ridgeValue = sampleRidges(x, z);
            const float step = static_cast<float>(stencil);
            const float gx = (sampleRidges(x + stencil, z) -
                              sampleRidges(x - stencil, z)) /
                             (2.0f * step);
            const float gz = (sampleRidges(x, z + stencil) -
                              sampleRidges(x, z - stencil)) /
                             (2.0f * step);
            const float gradient = std::sqrt(gx * gx + gz * gz);
            if (!(gradient > 1.0e-6f)) return 0.0f;
            const float distance = std::fabs(ridgeValue) / gradient;
            const float t = std::clamp(1.0f - distance / riverBiomeHalfWidth, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }


        // Lake footprint membership, normalised to 0 (outside) .. 1 (core).
        //
        // Two fields compose here. The SHAPE field (kingscraft_lake) is a
        // pond-sized wavelength: on its own, thresholded at lakeOuter, it makes
        // a pond of the right size but sprinkles them everywhere. The GATE
        // (kingscraft_lake_gate) is a much longer period; where it is high the
        // shape is used as-is, and where it is low the threshold is pushed up to
        // lakeCore so the pond is simply absent. Doing it by raising the
        // threshold rather than scaling the mask keeps each pond full-shape
        // (round, full depth) instead of tapering it to a sliver near the gate
        // edge -- so the ponds stay whole and the SPACING comes from the gate.
        //
        // 0 is exactly the pond's rim: a column with mask 0 has no lake over it
        // and is left untouched.
        //
        // Pure 2D, so the evals a column makes (carve, then fill) share the
        // graph memo.
        float lakeMask(int x, int z) const {
            if (lake < 0) return 0.0f;
            const float v = graph.eval(lake, x, 0, z);
            const float gate = lakeGateFactor(x, z);
            const float threshold = lakeOuter + (1.0f - gate) * (lakeCore - lakeOuter);
            float t = (v - threshold) / (lakeCore - lakeOuter);
            return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        }

        // Raw lake shape field, for diagnostics. Not a dial read at generation.
        float lakeShapeField(int x, int z) const {
            return lake < 0 ? 0.0f : graph.eval(lake, x, 0, z);
        }

        // Raw lake gate field, for diagnostics.
        float lakeGateField(int x, int z) const {
            return lakeGate < 0 ? 0.0f : graph.eval(lakeGate, x, 0, z);
        }

        // Where ponds may form, 0..1. A smoothstep over the gate field so the
        // pond's depth and width both fade to nothing at the edge of an enabled
        // stretch rather than stopping against a wall; see kingscraft_lake_gate.
        float lakeGateFactor(int x, int z) const {
            if (lakeGate < 0) return 0.0f;
            const float w = graph.eval(lakeGate, x, 0, z);
            float t = (w - lakeGateLo) / (lakeGateHi - lakeGateLo);
            t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            return t * t * (3.0f - 2.0f * t);
        }

        // One pond carved into a single column, with the normalised field value
        // standing in for the inverse distance:
        //
        //   bank  (mask < lakeShoreFrac)  the natural top is blended down to the
        //         waterline with a smoothstep, so ground beside a pond -- which
        //         on a hillside can stand ten blocks up -- runs out into the
        //         water instead of dropping off a lip. This is the same gentle
        //         grade the river valleys get.
        //   basin (mask >= lakeShoreFrac) the floor deepens from the waterline at
        //         the shore to lakeDepth at the core, min()'d against the top so
        //         a natural dip survives rather than being filled.
        //
        // A lake never raises ground: both branches min() against topLocal, so a
        // column already below the waterline is left exactly where it is.
        int carveLakeTop(int x, int z, int topLocal, int seaLocal) const {
            if (lake < 0 || topLocal < 0) return topLocal;
            const float t = lakeMask(x, z);
            if (!(t > 0.0f)) return topLocal;

            // Topmost water block; seaLocal is the surface plane, water is
            // written strictly below it.
            const int waterTop = seaLocal - 1;

            int carved;
            if (t < lakeShoreFrac) {
                const float u = t / lakeShoreFrac;
                const float s = u * u * (3.0f - 2.0f * u);
                const float blended = static_cast<float>(topLocal) +
                                      (static_cast<float>(waterTop) - static_cast<float>(topLocal)) * s;
                carved = std::min(topLocal, static_cast<int>(std::lround(blended)));
            } else {
                const float u = (t - lakeShoreFrac) / (1.0f - lakeShoreFrac);
                const float bedY = static_cast<float>(waterTop) - lakeDepth * u;
                carved = std::min(topLocal, static_cast<int>(std::lround(bedY)));
            }
            return carved;
        }

        // Optional lake shaping shared by terrain generation and biome queries.
        int carveWaterTop(int x, int z, int topLocal, int seaLocal) const {
            return carveLakeTop(x, z, topLocal, seaLocal);
        }

        // A lake is a water body only where its carve lowered natural land below
        // the water plane. Natural ocean floors can overlap the lake noise field
        // and must keep their ocean classification.
        bool isCarvedLakeWater(int naturalTopLocal, int carvedTopLocal, int seaLocal) const {
            return naturalTopLocal >= seaLocal && carvedTopLocal < seaLocal &&
                   carvedTopLocal < naturalTopLocal;
        }

        // SurfaceRules.StoneDepthRule samples minecraft:surface, and the
        // underground bands in material_rule/overworld/surface.json threshold the
        // same noise. Sampled as a plain 2D field.
        float sampleSurfaceNoise(int x, int z) const { return graph.eval(surfaceNoise, x, 0, z); }

        // NoiseRouterData.preliminarySurfaceLevel's upperBound: the highest y at
        // which terrain can possibly be solid. The generator starts its top-down
        // scan here instead of at the top of the world.
        float sampleSurfaceLevelUpperBound(int x, int z) const {
            return graph.eval(surfaceUpperBound, x, 0, z);
        }

    private:
        static constexpr float riverBiomeHalfWidth = 24.0f;
        // Lake shaping is a separate optional feature. Two fields make a pond;
        // lakeWavelength is the pond SIZE (the shape field is thresholded, so its period is how
        // big a pond comes out); lakeOuter..lakeCore is the band that ramps a
        // pond from its rim to its core; lakeShoreFrac is the fraction of that
        // ramp spent as a dry BANK (blended from the natural ground down to the
        // waterline) before the basin proper begins; lakeDepth is how far the
        // core floor sits below sea. lakeGateWavelength/lakeGateLo/Hi are the
        // long-period envelope that sets the pond SPACING: where the gate is low
        // the shape field's threshold is pushed to lakeCore and no pond forms.
        static constexpr float lakeWavelength = 160.0f;
        static constexpr float lakeOuter = 0.52f;
        static constexpr float lakeCore = 0.62f;
        static constexpr float lakeShoreFrac = 0.30f;
        static constexpr float lakeDepth = 4.0f;
        static constexpr float lakeGateWavelength = 1024.0f;
        static constexpr float lakeGateLo = 0.28f;  // gate reaches 0 here
        static constexpr float lakeGateHi = 0.44f;  // gate reaches 1 here

        int addNoise(const PositionalRandomFactory& rootFactory, const std::string& id) {
            const std::string noiseIdentifier = ResourceKey::of("minecraft", id).getIdentifier();
            const std::unique_ptr<RandomSource> seeded = rootFactory.fromHashOf(noiseIdentifier);
            NormalNoise noise(parameters(id));
            noise.create(*seeded);
            return graph.addNoise(std::move(noise));
        }

        // NoiseRouterData.offsetToDepth(offset) = yClampedGradient(-64, 320, 1.5, -1.5) + offset
        int offsetToDepth(int offsetFn) {
            return graph.add(graph.yLinearGradient(minY, maxY, 1.5f, -1.5f), offsetFn);
        }

        int noiseGradientDensity(int factorFn, int depthWithJaggedness) {
            return graph.mulConst(graph.quarterNegative(graph.mul(depthWithJaggedness, factorFn)), 4.0f);
        }

        // NoiseRouterData.postProcess(slide, 4, 8)
        //   = interpolated(blendDensity(slide) * 0.64, cellSizeXz, cellSizeY)
        // blendDensity is the identity without a Blender, and squeeze() is an
        // optimisation hint with no effect on values.
        int postProcess(int slide, int cellSizeXz, int cellSizeY) {
            return graph.interpolated(graph.mulConst(slide, 0.64f), cellSizeXz, cellSizeY);
        }

        // slideDensity(amplified=false, caves):
        //   slide(caves, -64, 384, 80, 64, -0.078125, 0, 24, 0.1171875)
        int slideDensity(int caves) {
            const int topStartY = minY + height - 80;  // 240
            const int topEndY = minY + height - 64;    // 256
            const int bottomStartY = minY + 0;         // -64
            const int bottomEndY = minY + 24;          // -40

            // NoiseRouterData.slide:
            //   noiseValue   = lerp(topFactor, topTarget, caves)
            //   result       = lerp(bottomFactor, bottomTarget, noiseValue)
            // The blend target is the lerp's FIRST argument, so at factor 0 the
            // result is the target and at factor 1 it is the noise.
            const int topFactor = graph.yLinearGradient(topStartY, topEndY, 1.0f, 0.0f);
            const int noiseValue = graph.lerpConstFirst(topFactor, -0.078125f, caves);
            const int bottomFactor = graph.yLinearGradient(bottomStartY, bottomEndY, 0.0f, 1.0f);
            return graph.lerpConstFirst(bottomFactor, 0.1171875f, noiseValue);
        }

        // NoiseRouterData.preliminarySurfaceLevel(offset, factor, amplified=false):
        //   upperBound = clamp(remap(0.2734375 / factor - offset, 1.5, -1.5, -64, 320), -40, 320)
        //   density    = findTopSurface(
        //                    slideDensity(clamp(noiseGradientDensity(factor, depth) - 0.703125, -64, 64))
        //                                - 0.390625,
        //                    upperBound, -64, 8)
        int buildPreliminarySurfaceLevel(int offsetFn, int factorFn) {
            // DensityFunctions.div(constant(0.2734375F), factor), not a multiply.
            const int quotient = graph.div(graph.constant(0.2734375f), factorFn);
            const int upperBound =
                graph.clamp(graph.remap(graph.sub(quotient, offsetFn), 1.5f, -1.5f, -64.0f, 320.0f), -40.0f,
                            320.0f);

            const int gradient = noiseGradientDensity(factorFn, offsetToDepth(offsetFn));
            const int clamped = graph.clamp(graph.addConst(gradient, -0.703125f), -64.0f, 64.0f);
            const int density = graph.addConst(slideDensity(clamped), -0.390625f);

            surfaceUpperBound = upperBound;
            return graph.findTopSurface(density, upperBound, minY, 8);
        }

        // ---- TerrainProvider overworldOffset ---------------------------
        //
        // Only the inland branches (mid/high) take shape dials. beach and low are
        // the coastline and shallow shelf, whose narrow height range is what makes
        // beaches and ocean floors behave; widening those would flood the coasts.
        static CubicSpline buildOffsetSpline(int continents, int erosion, int foldedRidges,
                                              const kc::engine::TerrainShape& shape) {
            const CubicSpline beach = buildErosionOffsetSpline(erosion, foldedRidges, -0.15f, 0.0f, 0.0f, 0.1f,
                                                              0.0f, -0.03f, false, false);
            const CubicSpline low = buildErosionOffsetSpline(erosion, foldedRidges, -0.1f, 0.03f, 0.1f, 0.1f,
                                                             0.01f, -0.03f, false, false);
            // mountainFactor (the 6th argument) is left at the vanilla 0.7 / 1.0:
            // it scales the MOUNTAIN splines, not the lowlands, so it must not
            // follow the lowland dials or dialling up the plains would also
            // inflate every peak.
            const CubicSpline mid = buildErosionOffsetSpline(erosion, foldedRidges, -0.1f, shape.lowlandHill,
                                                             shape.lowlandTall, 0.7f, shape.lowlandPlain,
                                                             -0.03f, true, true);
            const CubicSpline high = buildErosionOffsetSpline(erosion, foldedRidges, -0.05f, shape.lowlandHill,
                                                              shape.lowlandTall, 1.0f, shape.lowlandPlain,
                                                              0.01f, true, true);

            CubicSplineBuilder b(continents, SplineValueTransform::Identity);
            b.addPoint(-1.1f, 0.044f);
            b.addPoint(-1.02f, -0.2222f);
            b.addPoint(-0.51f, -0.2222f);
            b.addPoint(-0.44f, -0.12f);
            b.addPoint(-0.18f, -0.12f);
            b.addNestedPoint(-0.16f, beach);
            b.addNestedPoint(-0.15f, beach);
            b.addNestedPoint(-0.1f, low);
            b.addNestedPoint(0.25f, mid);
            b.addNestedPoint(1.0f, high);
            return b.build();
        }

        // ---- TerrainProvider overworldFactor ---------------------------
        static CubicSpline buildFactorSpline(int continents, int erosion, int weirdness, int ridges) {
            CubicSplineBuilder b(continents, SplineValueTransform::Identity);
            b.addPoint(-0.19f, 3.95f);
            b.addNestedPoint(-0.15f, erosionFactor(erosion, weirdness, ridges, 6.25f, true));
            b.addNestedPoint(-0.1f, erosionFactor(erosion, weirdness, ridges, 5.47f, true));
            b.addNestedPoint(0.03f, erosionFactor(erosion, weirdness, ridges, 5.08f, true));
            b.addNestedPoint(0.06f, erosionFactor(erosion, weirdness, ridges, 4.69f, false));
            return b.build();
        }

        static CubicSpline erosionFactor(int erosion, int weirdness, int ridges, float baseValue,
                                         bool shatteredTerrain) {
            const CubicSpline baseSpline = weirdnessSpline(weirdness, -0.2f, 6.3f, 0.2f, baseValue);

            CubicSplineBuilder b(erosion, SplineValueTransform::Identity);
            b.addNestedPoint(-0.6f, baseSpline);
            b.addNestedPoint(-0.5f, weirdnessSpline(weirdness, -0.05f, 6.3f, 0.05f, 2.67f));
            b.addNestedPoint(-0.35f, baseSpline);
            b.addNestedPoint(-0.25f, baseSpline);
            b.addNestedPoint(-0.1f, weirdnessSpline(weirdness, -0.05f, 2.67f, 0.05f, 6.3f));
            b.addNestedPoint(0.03f, baseSpline);

            if (shatteredTerrain) {
                const CubicSpline weirdnessShattered = weirdnessSpline(weirdness, 0.0f, baseValue, 0.1f, 0.625f);
                CubicSplineBuilder rb(ridges, SplineValueTransform::Identity);
                rb.addPoint(-0.9f, baseValue);
                rb.addNestedPoint(-0.69f, weirdnessShattered);
                const CubicSpline ridgesShattered = rb.build();

                b.addPoint(0.35f, baseValue);
                b.addNestedPoint(0.45f, ridgesShattered);
                b.addNestedPoint(0.55f, ridgesShattered);
                b.addPoint(0.62f, baseValue);
            } else {
                CubicSplineBuilder e(ridges, SplineValueTransform::Identity);
                e.addNestedPoint(-0.7f, baseSpline);
                e.addPoint(-0.15f, 1.37f);
                const CubicSpline extremeHills = e.build();

                CubicSplineBuilder p(ridges, SplineValueTransform::Identity);
                p.addNestedPoint(0.45f, baseSpline);
                p.addPoint(0.7f, 1.56f);
                const CubicSpline extra3d = p.build();

                b.addNestedPoint(0.05f, extra3d);
                b.addNestedPoint(0.4f, extra3d);
                b.addNestedPoint(0.45f, extremeHills);
                b.addNestedPoint(0.55f, extremeHills);
                b.addPoint(0.58f, baseValue);
            }
            return b.build();
        }

        static CubicSpline weirdnessSpline(int weirdness, float loc1, float val1, float loc2, float val2) {
            CubicSplineBuilder b(weirdness, SplineValueTransform::Identity);
            b.addPoint(loc1, val1);
            b.addPoint(loc2, val2);
            return b.build();
        }

        // ---- TerrainProvider overworldJaggedness -----------------------
        static CubicSpline buildJaggednessSpline(int continents, int erosion, int weirdness, int ridges) {
            const CubicSpline at03 = erosionJaggedness(erosion, weirdness, ridges, 1.0f, 0.5f, 0.0f, 0.0f);
            const CubicSpline at065 = erosionJaggedness(erosion, weirdness, ridges, 1.0f, 1.0f, 1.0f, 0.0f);

            CubicSplineBuilder b(continents, SplineValueTransform::Identity);
            b.addPoint(-0.11f, 0.0f);
            b.addNestedPoint(0.03f, at03);
            b.addNestedPoint(0.65f, at065);
            return b.build();
        }

        static CubicSpline erosionJaggedness(int erosion, int weirdness, int ridges,
                                              float peakRidgeErosion0, float peakRidgeErosion1,
                                              float highRidgeErosion0, float highRidgeErosion1) {
            const CubicSpline atErosion0 =
                ridgeJaggedness(weirdness, ridges, peakRidgeErosion0, highRidgeErosion0);
            const CubicSpline atErosion1 =
                ridgeJaggedness(weirdness, ridges, peakRidgeErosion1, highRidgeErosion1);

            CubicSplineBuilder b(erosion, SplineValueTransform::Identity);
            b.addNestedPoint(-1.0f, atErosion0);
            b.addNestedPoint(-0.78f, atErosion1);
            b.addNestedPoint(-0.5775f, atErosion1);
            b.addPoint(-0.375f, 0.0f);
            return b.build();
        }

        static float peaksAndValleys(float weirdness) {
            return -(std::fabs(std::fabs(weirdness) - 0.6666667f) - 0.33333334f) * 3.0f;
        }

        static CubicSpline ridgeJaggedness(int weirdness, int ridges, float peakRidge, float highRidge) {
            const float highSliceStart = peaksAndValleys(0.4f);
            const float highSliceEnd = peaksAndValleys(0.56666666f);
            const float highSliceMiddle = (highSliceStart + highSliceEnd) / 2.0f;

            CubicSplineBuilder b(ridges, SplineValueTransform::Identity);
            b.addPoint(highSliceStart, 0.0f);
            if (highRidge > 0.0f) {
                b.addNestedPoint(highSliceMiddle, weirdnessJaggedness(weirdness, highRidge));
            } else {
                b.addPoint(highSliceMiddle, 0.0f);
            }
            if (peakRidge > 0.0f) {
                b.addNestedPoint(1.0f, weirdnessJaggedness(weirdness, peakRidge));
            } else {
                b.addPoint(1.0f, 0.0f);
            }
            return b.build();
        }

        static CubicSpline weirdnessJaggedness(int weirdness, float jaggednessFactor) {
            CubicSplineBuilder b(weirdness, SplineValueTransform::Identity);
            b.addPoint(-0.01f, 0.63f * jaggednessFactor);
            b.addPoint(0.01f, 0.3f * jaggednessFactor);
            return b.build();
        }

        // ---- TerrainProvider buildErosionOffsetSpline -------------------
        static CubicSpline buildErosionOffsetSpline(int erosion, int foldedRidges, float lowValley, float hill,
                                                    float tallHill, float mountainFactor, float plain,
                                                    float swamp, bool includeExtremeHills, bool saddle) {
            const CubicSpline veryLowErosionMountains = mountainRidgeSpline(
                foldedRidges, lerp(mountainFactor, 0.6f, 1.5f), saddle);
            const CubicSpline lowErosionMountains =
                mountainRidgeSpline(foldedRidges, lerp(mountainFactor, 0.6f, 1.0f), saddle);
            const CubicSpline mountains = mountainRidgeSpline(foldedRidges, mountainFactor, saddle);
            const CubicSpline widePlateau =
                ridgeSpline(foldedRidges, lowValley - 0.15f, 0.5f * mountainFactor,
                            // Vanilla writes MathHelper.lerp(0.5, 0.5, 0.5) here,
                            // which is 0.5 + 0.5 * (0.5 - 0.5) == 0.5, so it is
                            // the same knot as the one below it. Spelled out to
                            // match rather than left as a no-op call.
                            0.5f * mountainFactor, 0.5f * mountainFactor,
                            0.6f * mountainFactor, 0.5f);
            const CubicSpline narrowPlateau =
                ridgeSpline(foldedRidges, lowValley, plain * mountainFactor, hill * mountainFactor,
                            0.5f * mountainFactor, 0.6f * mountainFactor, 0.5f);
            const CubicSpline plains = ridgeSpline(foldedRidges, lowValley, plain, plain, hill, tallHill, 0.5f);
            const CubicSpline plainsFarInland =
                ridgeSpline(foldedRidges, lowValley, plain, plain, hill, tallHill, 0.5f);

            CubicSplineBuilder extreme(foldedRidges, SplineValueTransform::Identity);
            extreme.addPoint(-1.0f, lowValley);
            extreme.addNestedPoint(-0.4f, plains);
            extreme.addPoint(0.0f, tallHill + 0.07f);
            const CubicSpline extremeHills = extreme.build();

            const CubicSpline swamps =
                ridgeSpline(foldedRidges, -0.02f, swamp, swamp, hill, tallHill, 0.0f);

            CubicSplineBuilder b(erosion, SplineValueTransform::Identity);
            b.addNestedPoint(-0.85f, veryLowErosionMountains);
            b.addNestedPoint(-0.7f, lowErosionMountains);
            b.addNestedPoint(-0.4f, mountains);
            b.addNestedPoint(-0.35f, widePlateau);
            b.addNestedPoint(-0.1f, narrowPlateau);
            b.addNestedPoint(0.2f, plains);
            if (includeExtremeHills) {
                b.addNestedPoint(0.4f, plainsFarInland);
                b.addNestedPoint(0.45f, extremeHills);
                b.addNestedPoint(0.55f, extremeHills);
                b.addNestedPoint(0.58f, plainsFarInland);
            }
            b.addNestedPoint(0.7f, swamps);
            return b.build();
        }

        static float lerp(float alpha, float p0, float p1) { return p0 + alpha * (p1 - p0); }

        // TerrainProvider.mountainContinentalness
        static float mountainContinentalness(float ridge, float modulation) {
            constexpr float ridgeOffset = 1.17f;
            constexpr float ridgeAmplitude = 0.46082947f;
            const float ridgeSlope = 1.0f - (1.0f - modulation) * 0.5f;
            const float ridgeIntersect = 0.5f * (1.0f - modulation);
            const float adjustedRidgeHeight = (ridge + ridgeOffset) * ridgeAmplitude;
            const float continentalness = adjustedRidgeHeight * ridgeSlope - ridgeIntersect;
            return ridge < -0.7f ? std::fmax(continentalness, -0.2222f) : std::fmax(continentalness, 0.0f);
        }

        // TerrainProvider.calculateMountainRidgeZeroContinentalnessPoint
        static float ridgeZeroContinentalnessPoint(float modulation) {
            constexpr float ridgeOffset = 1.17f;
            constexpr float ridgeAmplitude = 0.46082947f;
            const float ridgeSlope = 1.0f - (1.0f - modulation) * 0.5f;
            const float ridgeIntersect = 0.5f * (1.0f - modulation);
            return ridgeIntersect / (ridgeAmplitude * ridgeSlope) - ridgeOffset;
        }

        // TerrainProvider.buildMountainRidgeSplineWithPoints
        static CubicSpline mountainRidgeSpline(int foldedRidges, float modulation, bool saddle) {
            const float minPointContinentalness = mountainContinentalness(-1.0f, modulation);
            const float maxPointContinentalness = mountainContinentalness(1.0f, modulation);
            const float ridgeZeroPoint = ridgeZeroContinentalnessPoint(modulation);

            CubicSplineBuilder b(foldedRidges, SplineValueTransform::Identity);
            if (-0.65f < ridgeZeroPoint && ridgeZeroPoint < 1.0f) {
                const float afterRiverThreshold = mountainContinentalness(-0.65f, modulation);
                const float beforeRiverThreshold = mountainContinentalness(-0.75f, modulation);
                const float minPointDerivative = slope(minPointContinentalness, beforeRiverThreshold, -1.0f, -0.75f);
                b.addPoint(-1.0f, minPointContinentalness, minPointDerivative);
                b.addPoint(-0.75f, beforeRiverThreshold);
                b.addPoint(-0.65f, afterRiverThreshold);
                const float ridgeZeroContinentalness = mountainContinentalness(ridgeZeroPoint, modulation);
                const float maxPointDerivative = slope(ridgeZeroContinentalness, maxPointContinentalness, ridgeZeroPoint, 1.0f);
                constexpr float smallOffset = 0.01f;
                b.addPoint(ridgeZeroPoint - smallOffset, ridgeZeroContinentalness);
                b.addPoint(ridgeZeroPoint, ridgeZeroContinentalness, maxPointDerivative);
                b.addPoint(1.0f, maxPointContinentalness, maxPointDerivative);
            } else {
                const float simpleDerivative = slope(minPointContinentalness, maxPointContinentalness, -1.0f, 1.0f);
                if (saddle) {
                    b.addPoint(-1.0f, std::fmax(0.2f, minPointContinentalness));
                    b.addPoint(0.0f, lerp(0.5f, minPointContinentalness, maxPointContinentalness), simpleDerivative);
                } else {
                    b.addPoint(-1.0f, minPointContinentalness, simpleDerivative);
                }
                b.addPoint(1.0f, maxPointContinentalness, simpleDerivative);
            }
            return b.build();
        }

        static float slope(float y1, float y2, float x1, float x2) { return (y2 - y1) / (x2 - x1); }

        // TerrainProvider.ridgeSpline
        static CubicSpline ridgeSpline(int foldedRidges, float valley, float low, float mid, float high,
                                       float peaks, float minValleySteepness) {
            const float d1 = std::fmax(0.5f * (low - valley), minValleySteepness);
            const float d2 = 5.0f * (mid - low);

            CubicSplineBuilder b(foldedRidges, SplineValueTransform::Identity);
            b.addPoint(-1.0f, valley, d1);
            b.addPoint(-0.4f, low, std::fmin(d1, d2));
            b.addPoint(0.0f, mid, d2);
            b.addPoint(0.4f, high, 2.0f * (high - mid));
            b.addPoint(1.0f, peaks, 0.7f * (peaks - high));
            return b.build();
        }
    };

}
