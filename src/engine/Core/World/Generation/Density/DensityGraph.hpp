#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/Core/World/Chunk/Location.hpp"
#include "engine/Core/World/Generation/Noise/BlendedNoise.hpp"
#include "engine/Core/World/Generation/Density/CubicSpline.hpp"
#include "engine/Core/World/Generation/Noise/NormalNoise.hpp"

namespace kc::engine {

    // A flat, index-based density-function graph.
    //
    // Vanilla builds a deeply nested tree of record types and evaluates it through
    // virtual dispatch. Terrain is evaluated ~98k times per chunk (16x384x16) and the
    // graph is re-evaluated per Y band, so this keeps the same node semantics but
    // stores every operation in one vector with integer child indices. That makes the
    // graph buildable once and evaluable without a per-sample allocator.
    //
    // Node semantics are ports of the vanilla functions actually reachable from the
    // no-cave overworld router. The four always-constant vanilla functions
    // (blendAlpha, blendOffset, beardifier, blendDensity) are folded away: with no
    // Blender in scope blendDensity is the identity and the other three are 0.
    class DensityGraph {
    public:

        // Memoisation state. The Homelands graph is a DAG in which the same
        // spline/noise sub-expression is reachable by many paths from the root,
        // so a plain recursive walk re-evaluates it exponentially often. Two
        // coordinate-keyed caches are kept because the graph mixes two node kinds:
        //
        //  * "pure 2D" nodes (climate noises, shift noises, splines, and the
        //    findTopSurface scan) ignore y. They depend only on (x, z), so they
        //    are cached per column across the whole chunk -- including the corner
        //    columns of interpolated cells, which neighbouring columns share.
        //  * everything else is keyed on the full (x, y, z) sample point, so
        //    corners shared between adjacent 8-block cells and neighbouring chunk
        //    columns are evaluated once instead of once per probe.
        //
        // Each slot stores the values of every node evaluated at that coordinate
        // plus a bitmask of which nodes are filled, so child evals at the same
        // coordinate are a single array index. The tables are only flushed
        // between top-level eval() calls (never during recursion) by bumping an
        // epoch. This is pure memoisation: every cached value is the exact float
        // the graph computed for that coordinate, so terrain is bit-identical.
        struct SampleCache {
            // One slot per coordinate holds the values of ALL nodes evaluated at
            // that coordinate, plus a bitmask of which nodes are filled. Sizes
            // cover a whole 16x16 chunk (~285 (x,z) columns, ~1500 (x,y,z)
            // corner/probe points) with headroom, so a chunk never evicts
            // mid-generation. Both tables are fixed-size, no heap work on the
            // hot path; arrays are sized once per graph.
            static constexpr size_t CAP2 = 2048;
            static constexpr size_t CAP3 = 16384;
            static constexpr size_t MASK2 = CAP2 - 1;
            static constexpr size_t MASK3 = CAP3 - 1;

            struct Entry2 {
                Location location;
                uint32_t epoch = 0;
            };
            struct Entry3 {
                Location location;
                uint32_t epoch = 0;
            };

            // thread_local, so it outlives individual graphs. `owner` is the
            // graph's address: a mismatch (e.g. a reseed with a new seed)
            // invalidates every cached value even if node counts match.
            const void* owner = nullptr;
            int depth = 0; // guards against flushing during nested evaluation
            size_t nodes = 0, words = 0;
            uint32_t epoch2 = 1, epoch3 = 1;
            size_t count2 = 0, count3 = 0;
            size_t last2 = SIZE_MAX, last3 = SIZE_MAX;
            std::vector<Entry2> entries2;
            std::vector<Entry3> entries3;
            // Uninitialised: epoch checks guard validity and each slot's bitmask
            // is cleared when the slot is claimed, so no zero-fill is needed.
            std::unique_ptr<float[]> values2, values3;
            std::unique_ptr<uint64_t[]> bits2, bits3;

            void bind(const void* graph, size_t nodeCount) {
                owner = graph;
                if (nodes != nodeCount) {
                    nodes = nodeCount;
                    words = (nodeCount + 63) / 64;
                    entries2.assign(CAP2, {});
                    entries3.assign(CAP3, {});
                    values2 = std::make_unique<float[]>(CAP2 * nodeCount);
                    values3 = std::make_unique<float[]>(CAP3 * nodeCount);
                    bits2 = std::make_unique<uint64_t[]>(CAP2 * words);
                    bits3 = std::make_unique<uint64_t[]>(CAP3 * words);
                }
                flush();
            }

            void flush() {
                if (++epoch2 == 0) {
                    for (auto& e : entries2) e.epoch = 0;
                    epoch2 = 1;
                }
                if (++epoch3 == 0) {
                    for (auto& e : entries3) e.epoch = 0;
                    epoch3 = 1;
                }
                count2 = count3 = 0;
                last2 = last3 = SIZE_MAX;
            }
        };

        enum class Kind {
            Constant,
            Noise2d,   // shiftedNoise2d(shiftX, shiftZ, xzScale, noise)
            Noise3d,   // noise(noise, xzScale, yScale, shiftX, shiftZ)
            ShiftA,    // shiftA(noise)
            ShiftB,    // shiftB(noise)
            Blended,   // BlendedNoise
            Add,
            Sub,
            Mul,
            Div,
            Min,
            Max,
            Abs,
            Clamp,
            // 26.3 implements half_negative and quarter_negative as
            // UnaryFunction.LeakyReLUSampler: `v > 0 ? v : v * factor`. This is NOT the
            // older modular sawtooth `x - floor(x / n) * n`; getting it wrong turns the
            // terrain density gradient into a discontinuous sawtooth.
            HalfNegative,
            QuarterNegative,
            Lerp3,     // lerp(alpha, first, second) with three child functions
            LerpConst,
            LerpConstFirst, // lerp(alpha, constValue, second): target + alpha*(second-target)
            YLinearGradient,
            Interpolated,
            Spline,
            FindTopSurface,
        };

        struct Node {
            Kind kind = Kind::Constant;
            float c0 = 0.0f, c1 = 0.0f, c2 = 0.0f, c3 = 0.0f;
            // Noise scales are double in vanilla (NoiseFunction takes double xzScale /
            // yScale). `blockX + shiftX` is a float, but multiplying that by a double
            // scale widens to double BEFORE the multiply. Doing the multiply in float
            // instead costs about 1e-3 in the final density, which is visible in the
            // terrain shape, so d0/d1 must stay double.
            double d0 = 0.0, d1 = 0.0;
            int a = -1, b = -1, c = -1;
            int noise = -1;
            int spline = -1;
            int cellSizeXz = 0;
            int cellSizeY = 0;
            int lowerBound = 0;
            int toY = 0;
        };

        // ---- construction -------------------------------------------------

        int constant(float value) {
            Node n;
            n.kind = Kind::Constant;
            n.c0 = value;
            return push(n);
        }

        int zero() { return constant(0.0f); }

        int noise2d(int shiftX, int shiftZ, double xzScale, int noiseIndex) {
            Node n;
            n.kind = Kind::Noise2d;
            n.a = shiftX;
            n.b = shiftZ;
            n.d0 = xzScale;
            n.noise = noiseIndex;
            return push(n);
        }

        int noise3d(int noiseIndex, double xzScale, double yScale, int shiftX = -1, int shiftZ = -1) {
            Node n;
            n.kind = Kind::Noise3d;
            n.noise = noiseIndex;
            n.d0 = xzScale;
            n.d1 = yScale;
            n.a = shiftX;
            n.b = shiftZ;
            return push(n);
        }

        int shiftA(int noiseIndex) {
            Node n;
            n.kind = Kind::ShiftA;
            n.noise = noiseIndex;
            return push(n);
        }

        int shiftB(int noiseIndex) {
            Node n;
            n.kind = Kind::ShiftB;
            n.noise = noiseIndex;
            return push(n);
        }

        int blended(int index) {
            Node n;
            n.kind = Kind::Blended;
            n.noise = index;
            return push(n);
        }

        int add(int a, int b) { return binary(Kind::Add, a, b); }
        int sub(int a, int b) { return binary(Kind::Sub, a, b); }
        int mul(int a, int b) { return binary(Kind::Mul, a, b); }
        int div(int a, int b) { return binary(Kind::Div, a, b); }
        int min(int a, int b) { return binary(Kind::Min, a, b); }
        int max(int a, int b) { return binary(Kind::Max, a, b); }

        int abs(int a) { return unary(Kind::Abs, a); }
        int halfNegative(int a) { return unary(Kind::HalfNegative, a); }
        int quarterNegative(int a) { return unary(Kind::QuarterNegative, a); }
        int clamp(int a, float lo, float hi) {
            Node n;
            n.kind = Kind::Clamp;
            n.a = a;
            n.c0 = lo;
            n.c1 = hi;
            return push(n);
        }
        int mulConst(int a, float value) { return mul(a, constant(value)); }
        int addConst(int a, float value) { return add(a, constant(value)); }

        int lerp3(int alpha, int first, int second) {
            Node n;
            n.kind = Kind::Lerp3;
            n.a = alpha;
            n.b = first;
            n.c = second;
            return push(n);
        }

        // LerpFunction(alpha, first, second) with `first` a constant:
        //   Mth.lerp(alpha, first, second) = first + alpha * (second - first)
        // The constant is the lerp's FIRST argument, which is the opposite of
        // lerpConstSecond; getting this backwards silently flattens the terrain.
        int lerpConstFirst(int alpha, float first, int second) {
            Node n;
            n.kind = Kind::LerpConstFirst;
            n.a = alpha;
            n.b = second;
            n.c0 = first;
            return push(n);
        }

        int lerpConstSecond(int alpha, int first, float second) {
            Node n;
            n.kind = Kind::LerpConst;
            n.a = alpha;
            n.b = first;
            n.c0 = second;
            return push(n);
        }

        // GradientFunction(Y, CLAMP_TO_EDGE, fromY, toY, fromValue, toValue):
        // a clamped linear ramp along Y.
        int yLinearGradient(int fromY, int toY, float fromValue, float toValue) {
            Node n;
            n.kind = Kind::YLinearGradient;
            n.c0 = fromValue;
            n.c1 = toValue;
            n.c2 = (toValue - fromValue) / static_cast<float>(toY - fromY);
            n.lowerBound = fromY;
            n.toY = toY;
            return push(n);
        }

        int interpolated(int input, int cellSizeXz, int cellSizeY) {
            Node n;
            n.kind = Kind::Interpolated;
            n.a = input;
            n.cellSizeXz = cellSizeXz;
            n.cellSizeY = cellSizeY;
            return push(n);
        }

        int spline(int splineIndex) {
            Node n;
            n.kind = Kind::Spline;
            n.spline = splineIndex;
            return push(n);
        }

        int findTopSurface(int density, int upperBound, int lowerBound, int cellHeight) {
            Node n;
            n.kind = Kind::FindTopSurface;
            n.a = density;
            n.b = upperBound;
            n.lowerBound = lowerBound;
            n.cellSizeY = cellHeight;
            return push(n);
        }

        // DensityFunctions.remap(x, fromMin, fromMax, toMin, toMax) is a multiply and
        // an add; vanilla literally rewrites it into those two, so do the same and
        // skip the special case where the offset is zero.
        int remap(int input, float fromMin, float fromMax, float toMin, float toMax) {
            const float factor = (toMax - toMin) / (fromMax - fromMin);
            const float offset = toMin - fromMin * factor;
            const int scaled = mulConst(input, factor);
            return offset == 0.0f ? scaled : addConst(scaled, offset);
        }

        // ---- tables -------------------------------------------------------

        int addNoise(NormalNoise noise) {
            noises_.push_back(std::move(noise));
            return static_cast<int>(noises_.size()) - 1;
        }
        int addBlended(BlendedNoise noise) {
            blended_.push_back(std::move(noise));
            return static_cast<int>(blended_.size()) - 1;
        }
        int addSpline(CubicSpline s) {
            splines_.push_back(std::move(s));
            return static_cast<int>(splines_.size()) - 1;
        }
        void registerFunction(const std::string& id, int node) { functions_[id] = node; }
        int function(const std::string& id) const { return functions_.at(id); }
        bool hasFunction(const std::string& id) const { return functions_.count(id) != 0; }

        NormalNoise& noise(int index) { return noises_[static_cast<std::size_t>(index)]; }
        const NormalNoise& noise(int index) const { return noises_[static_cast<std::size_t>(index)]; }
        BlendedNoise& blendedNoise(int index) { return blended_[static_cast<std::size_t>(index)]; }
        const std::vector<CubicSpline>& splines() const { return splines_; }
        static SampleCache& sampleCache() { static thread_local SampleCache c; return c; }

        // Bind the thread's cache to this graph, dropping any state left by a
        // previous graph. Cheap: a single pointer compare in the steady state.
        SampleCache& claimCache() const {
            SampleCache& c = sampleCache();
            if (c.owner != this) c.bind(this, nodes_.size());
            return c;
        }
        const std::vector<Node>& nodes() const { return nodes_; }
        std::size_t functionCount() const { return functions_.size(); }
        std::size_t nodeCount() const { return nodes_.size(); }
        bool isPure2D(int index) const {
            const std::size_t i = static_cast<std::size_t>(index);
            return i < pure2d_.size() && pure2d_[i] != 0;
        }
        std::size_t pure2DCount() const { std::size_t n = 0; for (auto v : pure2d_) n += v; return n; }

        // ---- evaluation ---------------------------------------------------

        // NoiseFunction's samplers compute
        //     shifted:    blockX * xzScale + shiftX
        //     unshifted:  blockX * xzScale
        // in DOUBLE arithmetic: the block coordinate is scaled first and the shift
        // (a float, widened exactly) is added afterwards. There is no float
        // rounding of the coordinate+shift sum, so `x*0.25 + s` is the whole story.
        static double shifted(int coordinate, double shift, double scale) {
            return static_cast<double>(coordinate) * scale + shift;
        }

        static uint64_t mix64(uint64_t h) {
            h ^= h >> 33;
            h *= 0xff51afd7ed558ccdULL;
            h ^= h >> 33;
            h *= 0xc4ceb9fe1a85ec53ULL;
            h ^= h >> 33;
            return h;
        }
        static size_t hash2(int x, int z) {
            const uint64_t h = static_cast<uint64_t>(static_cast<uint32_t>(x)) * 0xbf58476d1ce4e5b9ULL ^
                               static_cast<uint64_t>(static_cast<uint32_t>(z)) * 0x94d049bb133111ebULL;
            return static_cast<size_t>(mix64(h)) & SampleCache::MASK2;
        }
        static size_t hash3(int x, int y, int z) {
            const uint64_t h = static_cast<uint64_t>(static_cast<uint32_t>(x)) * 0xbf58476d1ce4e5b9ULL ^
                               static_cast<uint64_t>(static_cast<uint32_t>(y)) * 0x94d049bb133111ebULL ^
                               static_cast<uint64_t>(static_cast<uint32_t>(z)) * 0xd6e8feb86659fd93ULL;
            return static_cast<size_t>(mix64(h)) & SampleCache::MASK3;
        }

        float eval(int index, int x, int y, int z) const {
            SampleCache& c = claimCache();
            // Flush only between top-level calls, never while a parent eval is
            // in flight on the stack. Epoch bump is O(1) and never invalidates
            // an active value.
            if (c.depth == 0 && (c.count2 > SampleCache::CAP2 * 3 / 4 ||
                                 c.count3 > SampleCache::CAP3 * 3 / 4)) {
                c.flush();
            }
            ++c.depth;
            const float r = evalCached(index, x, y, z, c);
            --c.depth;
            return r;
        }

        float evalCached(int index, int x, int y, int z, SampleCache& c) const {
            const size_t i = static_cast<size_t>(index);
            const uint64_t bit = uint64_t{1} << (i & 63);
            const size_t word = i >> 6;

            if (isPure2D(index)) {
                size_t slot = c.last2;
                if (slot == SIZE_MAX || c.entries2[slot].epoch != c.epoch2 ||
                    c.entries2[slot].location.x != x || c.entries2[slot].location.z != z) {
                    slot = hash2(x, z);
                    for (;;) {
                        SampleCache::Entry2& e = c.entries2[slot];
                        if (e.epoch != c.epoch2) {
                            e.location = Location{x, z};
                            e.epoch = c.epoch2;
                            uint64_t* slotBits = &c.bits2[slot * c.words];
                            for (size_t w = 0; w < c.words; ++w) slotBits[w] = 0;
                            ++c.count2;
                            break;
                        }
                        if (e.location.x == x && e.location.z == z) break;
                        slot = (slot + 1) & SampleCache::MASK2;
                    }
                    c.last2 = slot;
                }
                uint64_t* bits = &c.bits2[slot * c.words];
                if (bits[word] & bit) return c.values2[slot * c.nodes + i];
                const float r = evalUncached(index, x, y, z);
                bits[word] |= bit;
                c.values2[slot * c.nodes + i] = r;
                return r;
            }

            size_t slot = c.last3;
            if (slot == SIZE_MAX || c.entries3[slot].epoch != c.epoch3 ||
                c.entries3[slot].location.x != x || c.entries3[slot].location.y != y ||
                c.entries3[slot].location.z != z) {
                slot = hash3(x, y, z);
                for (;;) {
                    SampleCache::Entry3& e = c.entries3[slot];
                    if (e.epoch != c.epoch3) {
                        e.location = Location{x, y, z};
                        e.epoch = c.epoch3;
                        uint64_t* slotBits = &c.bits3[slot * c.words];
                        for (size_t w = 0; w < c.words; ++w) slotBits[w] = 0;
                        ++c.count3;
                        break;
                    }
                    if (e.location.x == x && e.location.y == y && e.location.z == z) break;
                    slot = (slot + 1) & SampleCache::MASK3;
                }
                c.last3 = slot;
            }
            uint64_t* bits = &c.bits3[slot * c.words];
            if (bits[word] & bit) return c.values3[slot * c.nodes + i];
            const float r = evalUncached(index, x, y, z);
            bits[word] |= bit;
            c.values3[slot * c.nodes + i] = r;
            return r;
        }

        // Marks every node whose value is independent of y. Pure 2D nodes are
        // memoised per column instead of per sample point, which is what turns
        // the spline/climate tree from O(384) work per column into O(1).
        // Call once after the graph is fully built.
        void computePurity() {
            const std::size_t count = nodes_.size();
            pure2d_.assign(count, 0);
            bool changed = true;
            while (changed) {
                changed = false;
                for (std::size_t i = 0; i < count; ++i) {
                    if (pure2d_[i] != 0) continue;
                    const Node& n = nodes_[i];
                    bool pure = false;
                    switch (n.kind) {
                        case Kind::Constant:
                            pure = true;
                            break;
                        case Kind::Noise2d:
                            pure = (n.a < 0 || pure2d_[static_cast<std::size_t>(n.a)] != 0) &&
                                   (n.b < 0 || pure2d_[static_cast<std::size_t>(n.b)] != 0);
                            break;
                        case Kind::ShiftA:
                        case Kind::ShiftB:
                            pure = true;
                            break;
                        case Kind::Add: case Kind::Sub: case Kind::Mul: case Kind::Div:
                        case Kind::Min: case Kind::Max: case Kind::Abs:
                        case Kind::HalfNegative: case Kind::QuarterNegative: case Kind::Clamp:
                        case Kind::LerpConst: case Kind::LerpConstFirst:
                            pure = (n.a < 0 || pure2d_[static_cast<std::size_t>(n.a)] != 0) &&
                                   (n.b < 0 || pure2d_[static_cast<std::size_t>(n.b)] != 0);
                            break;
                        case Kind::Lerp3: // three children: alpha, first, second
                            pure = (n.a < 0 || pure2d_[static_cast<std::size_t>(n.a)] != 0) &&
                                   (n.b < 0 || pure2d_[static_cast<std::size_t>(n.b)] != 0) &&
                                   (n.c < 0 || pure2d_[static_cast<std::size_t>(n.c)] != 0);
                            break;
                        case Kind::Spline:
                            // A spline's inputs are not in the node's a/b fields at
                            // all: its coordinate and every breakpoint live inside the
                            // (possibly nested) CubicSpline, so the whole subtree has
                            // to be walked. Missing this is silent -- the node is then
                            // treated as y-independent and returns a stale value for
                            // every y in the column.
                            pure = splineIsPure2D(splines()[static_cast<std::size_t>(n.spline)]);
                            break;
                        case Kind::FindTopSurface:
                            // Scans downward at fixed probe Ys derived from n.b
                            // (upperBound), so the result depends only on (x, z).
                            pure = (n.b < 0 || pure2d_[static_cast<std::size_t>(n.b)] != 0);
                            break;
                        default:
                            // Noise3d, Blended and Interpolated read y explicitly.
                            // YLinearGradient does too, and is the easy one to miss:
                            // it looks like a pure constant pair from the outside but
                            // its value is a ramp along y. Treating it as y-independent
                            // silently freezes every node above it to a single value
                            // for the whole column.
                            pure = false;
                            break;
                    }
                    if (pure) {
                        pure2d_[i] = 1;
                        changed = true;
                    }
                }
            }
        }

        float evalUncached(int index, int x, int y, int z) const {
            const Node& n = nodes_[static_cast<std::size_t>(index)];
            switch (n.kind) {
                case Kind::Constant:
                    return n.c0;

                case Kind::Noise2d: {
                    // shiftedNoise2d feeds the shift noises into x and z and samples
                    // with a y scale of zero, so the y argument is literally 0.
                    const double sx = n.a >= 0 ? eval(n.a, x, y, z) : 0.0;
                    const double sz = n.b >= 0 ? eval(n.b, x, y, z) : 0.0;
                    return noise(n.noise).getValue(shifted(x, sx, n.d0), 0.0, shifted(z, sz, n.d0));
                }

                case Kind::Noise3d: {
                    const double sx = n.a >= 0 ? eval(n.a, x, y, z) : 0.0;
                    const double sz = n.b >= 0 ? eval(n.b, x, y, z) : 0.0;
                    return noise(n.noise).getValue(shifted(x, sx, n.d0), y * n.d1, shifted(z, sz, n.d0));
                }

                case Kind::ShiftA:
                    // shiftA samples at (x * 0.25, 0, z * 0.25) and scales by 4.
                    return noise(n.noise).getValue(x * 0.25, 0.0, z * 0.25) * 4.0f;

                case Kind::ShiftB:
                    // shiftB swaps x and z; this asymmetry is intentional in vanilla.
                    return noise(n.noise).getValue(z * 0.25, 0.0, x * 0.25) * 4.0f;

                case Kind::Blended:
                    return blended_[static_cast<std::size_t>(n.noise)].sample(x, y, z);

                case Kind::Add:
                    return eval(n.a, x, y, z) + eval(n.b, x, y, z);

                case Kind::Sub:
                    return eval(n.a, x, y, z) - eval(n.b, x, y, z);

                case Kind::Mul:
                    return eval(n.a, x, y, z) * eval(n.b, x, y, z);

                case Kind::Div:
                    return eval(n.a, x, y, z) / eval(n.b, x, y, z);

                case Kind::Min: {
                    const float a = eval(n.a, x, y, z);
                    const float b = eval(n.b, x, y, z);
                    return a < b ? a : b;
                }

                case Kind::Max: {
                    const float a = eval(n.a, x, y, z);
                    const float b = eval(n.b, x, y, z);
                    return a > b ? a : b;
                }

                case Kind::Abs:
                    return std::fabs(eval(n.a, x, y, z));

                case Kind::Clamp: {
                    const float v = eval(n.a, x, y, z);
                    return v < n.c0 ? n.c0 : (v > n.c1 ? n.c1 : v);
                }

                // DensityFunctions.halfNegative(x)
                case Kind::HalfNegative:
                    return leakyReLU(eval(n.a, x, y, z), 0.5f);

                // DensityFunctions.quarterNegative(x)
                case Kind::QuarterNegative:
                    return leakyReLU(eval(n.a, x, y, z), 0.25f);

                case Kind::Lerp3: {
                    const float alpha = eval(n.a, x, y, z);
                    if (alpha == 0.0f) return eval(n.b, x, y, z);
                    if (alpha == 1.0f) return eval(n.c, x, y, z);
                    const float first = eval(n.b, x, y, z);
                    const float second = eval(n.c, x, y, z);
                    return first + alpha * (second - first);
                }

                case Kind::LerpConstFirst: {
                    const float alpha = eval(n.a, x, y, z);
                    if (alpha == 0.0f) return n.c0;
                    if (alpha == 1.0f) return eval(n.b, x, y, z);
                    const float second = eval(n.b, x, y, z);
                    return n.c0 + alpha * (second - n.c0);
                }

                case Kind::LerpConst: {
                    const float alpha = eval(n.a, x, y, z);
                    if (alpha == 0.0f) return eval(n.b, x, y, z);
                    if (alpha == 1.0f) return n.c0;
                    const float first = eval(n.b, x, y, z);
                    return first + alpha * (n.c0 - first);
                }

                case Kind::YLinearGradient: {
                    const int from = n.lowerBound;
                    const int clamped = y < from ? from : (y > n.toY ? n.toY : y);
                    return n.c0 + static_cast<float>(clamped - from) * n.c2;
                }

                case Kind::Interpolated:
                    return evalInterpolated(index, n, x, y, z);

                case Kind::Spline:
                    return applySpline(static_cast<std::size_t>(n.spline), x, y, z);

                case Kind::FindTopSurface:
                    return static_cast<float>(evalFindTopSurface(n, x, z));
            }
            return 0.0f;
        }

    private:
        bool splineIsPure2D(const CubicSpline& sp) const {
            if (sp.coordinate() >= 0 && !isPure2D(sp.coordinate())) return false;
            for (const auto& point : sp.points()) {
                if (point.child >= 0 && !splineIsPure2D(sp.child(point.child))) return false;
            }
            return true;
        }

        int push(Node n) {
            nodes_.push_back(n);
            return static_cast<int>(nodes_.size()) - 1;
        }

        int binary(Kind kind, int a, int b) {
            Node n;
            n.kind = kind;
            n.a = a;
            n.b = b;
            return push(n);
        }

        int unary(Kind kind, int a) {
            Node n;
            n.kind = kind;
            n.a = a;
            return push(n);
        }

        const CubicSpline& spline(std::size_t index) const { return splines_[index]; }

        // Samples the input at the eight cell corners surrounding the sample point and
        // trilinearly interpolates. The vanilla sampler works on volumes; the value
        // formula is a straight Mth.lerp2/lerp3 with alpha = offset / cellSize.
        float evalInterpolated(int index, const Node& n, int x, int y, int z) const {
            const int cellXz = n.cellSizeXz;
            const int cellY = n.cellSizeY;
            const int minCellX = floorDiv(x, cellXz);
            const int minCellY = floorDiv(y, cellY);
            const int minCellZ = floorDiv(z, cellXz);

            const int x0 = minCellX * cellXz;
            const int y0 = minCellY * cellY;
            const int z0 = minCellZ * cellXz;
            // Every corner goes through the coordinate-keyed cache, so corners
            // are shared across adjacent cells, neighbouring columns and
            // successive probes -- not just the single last cell of one node.
            const float v0 = eval(n.a, x0,           y0,           z0);
            const float v1 = eval(n.a, x0 + cellXz,  y0,           z0);
            const float v2 = eval(n.a, x0,           y0 + cellY,   z0);
            const float v3 = eval(n.a, x0 + cellXz,  y0 + cellY,   z0);
            const float v4 = eval(n.a, x0,           y0,           z0 + cellXz);
            const float v5 = eval(n.a, x0 + cellXz,  y0,           z0 + cellXz);
            const float v6 = eval(n.a, x0,           y0 + cellY,   z0 + cellXz);
            const float v7 = eval(n.a, x0 + cellXz,  y0 + cellY,   z0 + cellXz);

            // InterpolatedFunction precomputes 1.0F / cellSize and multiplies.
            const float invXz = 1.0f / static_cast<float>(cellXz);
            const float invY = 1.0f / static_cast<float>(cellY);
            const float alphaX = static_cast<float>(x - x0) * invXz;
            const float alphaY = static_cast<float>(y - y0) * invY;
            const float alphaZ = static_cast<float>(z - z0) * invXz;

            return lerp(alphaZ, lerp2(alphaX, alphaY, v0, v1, v2, v3),
                        lerp2(alphaX, alphaY, v4, v5, v6, v7));
        }

        // Scans downward from the rounded-down upper bound in cellHeight steps for the
        // first Y where the density function is positive.
        int evalFindTopSurface(const Node& n, int x, int z) const {
            const float upperBound = eval(n.b, x, 0, z);
            const int cellHeight = n.cellSizeY;
            int topY = static_cast<int>(std::floor(upperBound / static_cast<float>(cellHeight))) * cellHeight;
            if (topY <= n.lowerBound) return n.lowerBound;
            for (int probeY = topY; probeY >= n.lowerBound; probeY -= cellHeight) {
                if (eval(n.a, x, probeY, z) > 0.0f) return probeY;
            }
            return n.lowerBound;
        }

        float applySpline(std::size_t index, int x, int y, int z) const {
            return spline(index).apply([&](int fn) { return eval(fn, x, y, z); });
        }

        static int floorDiv(int a, int b) {
            const int q = a / b;
            return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
        }
        static float leakyReLU(float v, float negativeFactor) { return v > 0.0f ? v : v * negativeFactor; }
        static float lerp(float alpha, float p0, float p1) { return p0 + alpha * (p1 - p0); }
        static float lerp2(float a1, float a2, float x00, float x10, float x01, float x11) {
            return lerp(a2, lerp(a1, x00, x10), lerp(a1, x01, x11));
        }

        std::vector<Node> nodes_;
        std::vector<std::uint8_t> pure2d_;
        std::vector<NormalNoise> noises_;
        std::vector<BlendedNoise> blended_;
        std::vector<CubicSpline> splines_;
        std::unordered_map<std::string, int> functions_;
    };

}
