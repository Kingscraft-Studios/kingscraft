#include "engine/Core/World/SpawnFinder.hpp"

#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/World/Chunk.hpp"
#include "engine/Core/World/ITerrainGenerator.hpp"
#include "engine/Core/World/Location.hpp"
#include "engine/Core/World/World.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

#include <cmath>
#include <cstdlib>
#include <string>

namespace kc::engine {

    namespace {
        // How far the spawn search will walk from the requested point looking
        // for land, counted in whole chunks rather than blocks. A chunk is the
        // natural unit here: each one is asked for its best column in a single
        // heightmap pass, so a wider ring costs a few more reads rather than a
        // few hundred more.
        constexpr int spawnSearchChunks = 14;

        // How many chunks one tick is allowed to inspect. The sweep is resumable,
        // so this only sets how smoothly the search spreads across frames; it
        // caps the per-tick cost either way.
        constexpr int spawnChunksPerTick = 64;

        // How much of the search area must have actually streamed in before the
        // sweep is allowed to conclude "this is all ocean" and settle for the
        // shallowest column. Without this the search can finish sweeping unloaded
        // chunks and drop the player on the seabed mid-load.
        constexpr int spawnMinInspectedChunks = 32;

        // How far above the waterline a column has to sit before the initial
        // scan will accept it. Two blocks of freeboard keeps the player out of
        // the shallows where waves and any future water motion would reach them.
        constexpr int spawnDryMargin = 2;

        // How far the surface is allowed to differ between a spawn candidate and
        // the blocks right beside it. One block is enough to walk off; anything
        // more means a cliff or a spire, which is what used to drop the player
        // into a hole the moment they moved.
        constexpr int spawnPadStepTolerance = 1;

        // Candidate spacing for the pre-world scan: one chunk.
        constexpr int spawnCandidateStep = 16;
    }

    void SpawnFinder::reset() {
        ring_ = 0;
        step_ = 0;
        inspected_ = 0;
        haveBest_ = false;
        bestSurface_ = 0;
        bestX_ = 0;
        bestZ_ = 0;
    }

    // Picks the closest patch of dry land to (originX, originZ) so a new world
    // does not start the player in the middle of an ocean.
    //
    // This used to be a hardcoded (67, 67), which is fine for some seeds and
    // hopeless for others: with seed 1337 the nearest dry land is 384 blocks
    // away, well outside the render distance. Vanilla instead scans the terrain
    // for somewhere sensible, using the same density query as generateBlocks()
    // so the answer matches the terrain that will actually be built.
    //
    // The search policy lives here; the generator only answers "what is the
    // carved surface Y at this column?". Candidates step one chunk at a time to
    // keep the scan cheap, and each is accepted only when it sits on a small
    // flat dry pad, so the player never lands on a lone islet, a spire or the
    // lip of a cliff.
    std::optional<SpawnFinder::Column> SpawnFinder::findInitial(
        ITerrainGenerator& generator, int originX, int originZ, int maxRadiusBlocks) {
        const int sea = generator.spawnSeaLevel();

        const auto surfaceY = [&](int wx, int wz) {
            return generator.spawnSurfaceY(wx, wz);
        };

        // A candidate also has to be part of a small flat dry pad, not just a
        // single dry column. The player is 0.6 blocks wide and centred on the
        // chosen block, so anything a block higher or lower right beside them
        // would spawn them embedded in it or half over a drop -- the surface
        // level alone cannot see that, so the neighbours are checked too.
        //
        // The four sides are checked first because a cliff usually shows up
        // there; the diagonals are only paid for once those pass, which keeps
        // the scan about as expensive as the single-column version it replaces.
        const auto flatPad = [&](int wx, int wz, int centreY) {
            const int offsets[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1},
                                       {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
            for (int i = 0; i < 8; ++i) {
                const int ny = surfaceY(wx + offsets[i][0], wz + offsets[i][1]);
                const bool dry = ny > sea + spawnDryMargin;
                const bool level = std::abs(ny - centreY) <= spawnPadStepTolerance;
                if (!dry || !level) return false;
                if (i == 3) {   // sides are fine, now the corners
                    for (int j = 4; j < 8; ++j) {
                        const int cy = surfaceY(wx + offsets[j][0], wz + offsets[j][1]);
                        if (cy <= sea + spawnDryMargin
                            || std::abs(cy - centreY) > spawnPadStepTolerance) {
                            return false;
                        }
                    }
                    return true;
                }
            }
            return true;
        };

        for (int radius = 0; radius <= maxRadiusBlocks; radius += spawnCandidateStep) {
            for (int dx = -radius; dx <= radius; dx += spawnCandidateStep) {
                for (int dz = -radius; dz <= radius; dz += spawnCandidateStep) {
                    // Only the border of each ring, so the scan stays a spiral
                    // outwards instead of re-checking everything inside it.
                    const bool onBorder = radius == 0 || dx == -radius || dx == radius
                                          || dz == -radius || dz == radius;
                    if (!onBorder) continue;

                    const int wx = originX + dx;
                    const int wz = originZ + dz;
                    const int centreY = surfaceY(wx, wz);
                    if (centreY <= sea + spawnDryMargin) continue;
                    if (!flatPad(wx, wz, centreY)) continue;

                    // surfaceY is the top solid block; the caller stands the
                    // player one block above it.
                    return Column{wx, centreY, wz, true};
                }
            }
        }
        return std::nullopt;
    }

    // The old code took surface + 1 at a fixed column. Water is not collidable
    // (CollisionSystem.cpp) and there is no swimming, so whenever that column
    // happened to be ocean the player was dropped onto the seabed, fully
    // submerged, with no way out -- and the depenetration pass fighting the fall
    // every tick read as the camera drifting on its own.
    //
    // The sweep works a whole chunk at a time: read that chunk's OCEAN_FLOOR
    // heightmap once, keep its single highest column, and only that one column
    // needs a block lookup to confirm it is dry. Rings come in nearest-first, so
    // the first chunk that yields dry ground wins, and the sweep stops there.
    SpawnFinder::Result SpawnFinder::poll(const World& world, int originX, int originZ) {
        // The cell encoding of water. Taken straight off the key rather than
        // resolved through the registry: Blocks::WATER.getEncoded() IS the value
        // WaterBlock::getEncodedId() would return, and the old
        // getShared(...)->getEncodedId() round trip cost an O(n) scan of the whole
        // registry under a lock on every search tick -- and returned "registry
        // not up yet", failing the spawn search outright whenever this ran before
        // block registration finished.
        const uint64_t waterId = Blocks::WATER.getEncoded();

        const int cs = world.getChunkSize();
        if (cs <= 0) return {};

        // Fast gate. Until the spawn chunk itself has streamed in there is
        // nothing to search outward from.
        const int originGx = static_cast<int>(std::floor(originX / static_cast<float>(cs)));
        const int originGz = static_cast<int>(std::floor(originZ / static_cast<float>(cs)));
        if (!world.getChunk(originGx, originGz)) return {};

        int budget = spawnChunksPerTick;
        while (budget > 0) {
            // Where we are on the square spiral. Ring 0 is the spawn chunk
            // itself; each later ring is walked one chunk at a time around its
            // perimeter.
            const int ring = ring_;
            if (ring > spawnSearchChunks) break;       // sweep finished

            int ringDx = 0, ringDz = 0;
            if (ring == 0) {
                // The spawn chunk. Advance the cursor so it is not re-scanned.
                ring_ = 1;
            } else {
                const int side = 2 * ring;
                const int perim = 4 * side;
                const int i = step_;
                if (i >= perim) { ring_ = ring + 1; step_ = 0; continue; }
                if      (i < side)       { ringDx = -ring + i;        ringDz = -ring; }
                else if (i < 2 * side)   { ringDx =  ring;             ringDz = -ring + (i - side); }
                else if (i < 3 * side)   { ringDx =  ring - (i - 2 * side); ringDz =  ring; }
                else                     { ringDx = -ring;             ringDz =  ring - (i - 3 * side); }
                ++step_;
            }
            --budget;

            const Chunk* chunk = world.getChunk(originGx + ringDx, originGz + ringDz);
            if (!chunk) continue;                       // still streaming in

            // One heightmap pass for the whole chunk. OCEAN_FLOOR, because
            // water is ocean fill rather than ground -- see World::getSurfaceHeight.
            const int n = chunk->getBlockDataSize();
            int bestLocalY = -1, bestLocalX = 0, bestLocalZ = 0;
            for (int lz = 0; lz < n; ++lz) {
                for (int lx = 0; lx < n; ++lx) {
                    const int top = chunk->getOceanFloorTopY(lx, lz);
                    if (top > bestLocalY) { bestLocalY = top; bestLocalX = lx; bestLocalZ = lz; }
                }
            }
            if (bestLocalY < 0) continue;              // nothing but air
            ++inspected_;

            const int surfaceY = chunk->localToWorldY(bestLocalY);
            if (surfaceY >= world.getMaxY() - 1) continue;

            // Remember the highest ground anywhere seen. If the whole swept area
            // turns out to be water this is the shallowest point in it, which is
            // a far kinder outcome than the bottom of the sea.
            if (!haveBest_ || surfaceY > bestSurface_) {
                haveBest_ = true;
                bestSurface_ = surfaceY;
                bestX_ = (originGx + ringDx) * cs + bestLocalX;
                bestZ_ = (originGz + ringDz) * cs + bestLocalZ;
            }

            // Feet and head must both be clear of liquid, checked on the actual
            // block so this stays correct if water placement changes.
            const int feetLocal = chunk->worldToLocalY(surfaceY + 1);
            const int headLocal = chunk->worldToLocalY(surfaceY + 2);
            const bool submerged =
                chunk->getBlock(Location(bestLocalX, feetLocal, bestLocalZ)) == waterId ||
                chunk->getBlock(Location(bestLocalX, headLocal, bestLocalZ)) == waterId;
            if (submerged) continue;

            // Nearest dry ground wins, so the player lands as close to the
            // requested point as the map allows.
            const int wx = (originGx + ringDx) * cs + bestLocalX;
            const int wz = (originGz + ringDz) * cs + bestLocalZ;

            reset();   // this sweep is finished; the next request starts fresh
            LogUtils::info(ThreadName::GameLogic,
                "World", StringUtils::build("Spawn placed on dry land at ({}, {}, {})",
                    wx, surfaceY, wz));

            Result result;
            result.status = Status::Placed;
            result.column = Column{wx, surfaceY, wz, true};
            return result;
        }

        // Swept the whole area without finding dry ground. Commit to the
        // shallowest column rather than leaving the player falling forever --
        // but only once enough of the area has actually loaded to justify
        // concluding it really is all ocean. Otherwise restart the sweep and let
        // more chunks stream in first.
        if (ring_ > spawnSearchChunks) {
            if (inspected_ < spawnMinInspectedChunks) {
                reset();
                return {};
            }
            if (haveBest_) {
                const int surfaceY = bestSurface_;
                const int wx = bestX_;
                const int wz = bestZ_;
                const int inspected = inspected_;
                reset();
                LogUtils::warn(ThreadName::GameLogic,
                    "World", StringUtils::build(
                        "No dry land within {} chunks ({} loaded chunks inspected); settling on the shallowest water at ({}, {}, {})",
                        spawnSearchChunks, inspected, wx, surfaceY, wz));

                Result result;
                result.status = Status::Placed;
                result.column = Column{wx, surfaceY, wz, false};
                return result;
            }
        }

        return {};
    }

} // namespace kc::engine
