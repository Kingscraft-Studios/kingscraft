#include "engine/Renderer/World/TerrainRenderer.hpp"
#include "engine/Core/World/Chunk/ChunkKey.hpp"
#include "engine/Core/World/World.hpp"
#include "engine/Core/Math/Frustum.hpp"
#include "engine/Core/Config/RendererSettings.hpp"
#include "engine/Util/TimeUtil.hpp"
#include "engine/Core/World/Chunk/Chunk.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace kc::engine {

    static constexpr float FRUSTUM_MARGIN = 1.0f;
    static constexpr float OCCLUSION_EPSILON = 1.5f;
    static constexpr float OCCLUSION_NEAR_FACTOR = 4.0f;
    static constexpr float DDA_SAMPLE_OFFSET = 0.001f;
    static constexpr int OCCLUSION_GRID_SLACK = 2;   // extra columns past farPlane

    static uint64_t mixOcclusionHash(uint64_t hash, uint64_t value) {
        // Order-dependent boost-style mix: swapping two chunk generations must
        // not accidentally produce the same fingerprint.
        return hash ^ (value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2));
    }

    // DDA traversal of a single ray through chunk columns on the XZ plane.
    // Marks every column the ray passes through as "reached".
    // Stops when terrain heightmap blocks the ray.
    //
    // Terrain-only occlusion.
    // Replace with voxel DDA if world gains overhangs.
    //
    // Identical algorithm/thresholds as before, but the reached marks land in a
    // dense epoch-stamped grid instead of a hash set, and the blocking chunk is
    // resolved from that grid (no per-step hash lookups).
    static void traceRay(
        const glm::vec3& origin, const glm::vec3& dir,
        float maxDist, float cs, float epsilon,
        int camGx, int camGz, int side, int r,
        const std::vector<const Chunk*>& colGrid,
        std::vector<uint16_t>& reachStamp, uint16_t epoch) {
        int gx = static_cast<int>(std::floor(origin.x / cs));
        int gz = static_cast<int>(std::floor(origin.z / cs));

        int stepX = (dir.x >= 0.0f) ? 1 : -1;
        int stepZ = (dir.z >= 0.0f) ? 1 : -1;

        float tMaxX, tMaxZ, tDeltaX, tDeltaZ;

        if (std::abs(dir.x) > 1e-8f) {
            float invDirX = 1.0f / dir.x;
            float nextBoundaryX = (dir.x > 0.0f)
                ? static_cast<float>(gx + 1) * cs - origin.x
                : origin.x - static_cast<float>(gx) * cs;
            tMaxX = nextBoundaryX * std::abs(invDirX);
            tDeltaX = cs * std::abs(invDirX);
        } else {
            tMaxX = std::numeric_limits<float>::max();
            tDeltaX = std::numeric_limits<float>::max();
        }

        if (std::abs(dir.z) > 1e-8f) {
            float invDirZ = 1.0f / dir.z;
            float nextBoundaryZ = (dir.z > 0.0f)
                ? static_cast<float>(gz + 1) * cs - origin.z
                : origin.z - static_cast<float>(gz) * cs;
            tMaxZ = nextBoundaryZ * std::abs(invDirZ);
            tDeltaZ = cs * std::abs(invDirZ);
        } else {
            tMaxZ = std::numeric_limits<float>::max();
            tDeltaZ = std::numeric_limits<float>::max();
        }

        float t = 0.0f;

        while (t < maxDist) {
            // Mark this column as reached BEFORE checking blocking.
            // The blocking chunk itself must be visible (it's the wall you see).
            int dx = gx - camGx + r;
            int dz = gz - camGz + r;
            if (dx >= 0 && dx < side && dz >= 0 && dz < side) {
                size_t idx = static_cast<size_t>(dz) * static_cast<size_t>(side) + static_cast<size_t>(dx);
                reachStamp[idx] = epoch;

                // Check heightmap at this column
                const Chunk* chunk = colGrid[idx];
                if (chunk && chunk->getMaxHeight() > 0) {
                    // Sample slightly inside the cell to avoid boundary precision issues
                    float sampleT = t + DDA_SAMPLE_OFFSET;
                    float localX = origin.x + dir.x * sampleT - chunk->getWorldOrigin().x;
                    float localZ = origin.z + dir.z * sampleT - chunk->getWorldOrigin().z;
                    int lx = std::clamp(static_cast<int>(localX), 0, static_cast<int>(cs) - 1);
                    int lz = std::clamp(static_cast<int>(localZ), 0, static_cast<int>(cs) - 1);

                    float rayY = origin.y + dir.y * sampleT;
                    // OCEAN_FLOOR is the solid, non-liquid top: water is drawn
                    // translucent and must not count as occluding geometry.
                    // -1 means the column is empty.
                    const int topLocal = chunk->getOceanFloorTopY(lx, lz);
                    if (topLocal >= 0 &&
                        static_cast<float>(chunk->localToWorldY(topLocal)) > rayY + epsilon)
                        return;  // BLOCKED
                }
            }

            // Step to next column boundary
            if (tMaxX < tMaxZ) {
                t = tMaxX;
                tMaxX += tDeltaX;
                gx += stepX;
            } else {
                t = tMaxZ;
                tMaxZ += tDeltaZ;
                gz += stepZ;
            }
        }
    }


    void TerrainRenderer::computeFrustumVisibleChunks(
        const glm::vec3& cameraPos, const glm::mat4& viewProj,
        float cs, ChunkLookupFn lookupFn, void* lookupContext,
        const std::vector<Chunk*>& chunks, uint64_t mutationGen,
        ChunkOcclusionGenFn occlusionGenFn, void* occlusionContext) {
        auto& settings = RendererSettings::get();

        // Cache inverse viewProj — only recompute when viewProj changes.
        bool viewProjChanged = (!invVPCacheValid_ || viewProj != cachedViewProj_);
        if (viewProjChanged) {
            cachedInvVP_ = glm::inverse(viewProj);
            cachedViewProj_ = viewProj;
            invVPCacheValid_ = true;
        }

        int camGx = static_cast<int>(std::floor(cameraPos.x / cs));
        int camGz = static_cast<int>(std::floor(cameraPos.z / cs));

        const float maxDist = settings.farPlane;
        const int r = static_cast<int>(std::ceil(maxDist / cs)) + OCCLUSION_GRID_SLACK;
        const int side = 2 * r + 1;

        // Fingerprint only what the ray pass actually reads: the loaded chunk set
        // and the per-column OCEAN_FLOOR generation of chunks inside the grid.
        // An edit in an unloaded/far column, or one that does not move the solid
        // top, leaves this unchanged and keeps the cached reach stamps valid.
        uint64_t occlusionFingerprint = 0xcbf29ce484222325ull;
        for (const Chunk* chunk : chunks) {
            if (!chunk) continue;
            const glm::ivec2 gp = chunk->getGridPos();
            occlusionFingerprint = mixOcclusionHash(occlusionFingerprint, static_cast<uint64_t>(gp.x));
            occlusionFingerprint = mixOcclusionHash(occlusionFingerprint, static_cast<uint64_t>(gp.y));
            if (occlusionGenFn) {
                const int dx = gp.x - camGx;
                const int dz = gp.y - camGz;
                if (dx >= -r && dx <= r && dz >= -r && dz <= r) {
                    occlusionFingerprint = mixOcclusionHash(
                        occlusionFingerprint,
                        occlusionGenFn(gp.x, gp.y, occlusionContext));
                }
            }
        }
        if (!occlusionGenFn)
            occlusionFingerprint = mixOcclusionHash(occlusionFingerprint, mutationGen);

        // Temporal cache: same camera/view, same chunk set, same occlusion state.
        if (occlCacheValid_ && !viewProjChanged &&
            cameraPos == lastOcclCamPos_ &&
            occlusionFingerprint == lastOcclusionFingerprint_ &&
            chunks.size() == lastChunkCount_) {
            return;
        }

        // Underground detection.
        // Note: this tests "below highest terrain", not truly underground.
        // Indoor/cave scenarios may need refinement.
        const Chunk* camChunk = lookupFn ? lookupFn(camGx, camGz, lookupContext) : nullptr;
        bool underground = false;
        if (camChunk) {
            int lx = static_cast<int>(cameraPos.x - camChunk->getWorldOrigin().x);
            int lz = static_cast<int>(cameraPos.z - camChunk->getWorldOrigin().z);
            if (lx >= 0 && lx < static_cast<int>(cs) && lz >= 0 && lz < static_cast<int>(cs)) {
                const int topLocal = camChunk->getOceanFloorTopY(lx, lz);
                if (topLocal >= 0 &&
                    cameraPos.y < static_cast<float>(camChunk->localToWorldY(topLocal)) - 1.0f)
                    underground = true;
            }
        }

        int gridW = settings.occlusionGridW;
        int gridH = settings.occlusionGridH;

        const size_t total = static_cast<size_t>(side) * side;
        if (gridSide_ != side) {
            colGrid_.assign(total, nullptr);
            reachStamp_.assign(total, 0);
            gridSide_ = side;
            gridR_ = r;
            reachEpoch_ = 0;
        }

        // Invalidate the previous frame's stamps: reach then only reflects the
        // markers written below (none when underground, matching prior behavior
        // where the reached set was emptied before the underground bail-out).
        if (++reachEpoch_ == 0) {
            std::fill(reachStamp_.begin(), reachStamp_.end(), 0);
            reachEpoch_ = 1;
        }

        if (underground) {
            lastOcclCamPos_ = cameraPos;
            lastOcclusionFingerprint_ = occlusionFingerprint;
            lastChunkCount_ = chunks.size();
            occlCacheValid_ = true;
            return;     // Occlusion disabled underground — empty reach set
        }

        std::fill(colGrid_.begin(), colGrid_.end(), nullptr);
        for (Chunk* chunk : chunks) {
            if (!chunk) continue;
            glm::ivec2 gp = chunk->getGridPos();
            int dx = gp.x - camGx;
            int dz = gp.y - camGz;
            if (dx < -r || dx > r || dz < -r || dz > r) continue;
            colGrid_[static_cast<size_t>(dz + r) * side + static_cast<size_t>(dx + r)] = chunk;
        }

        // Per-cell far-plane targets — rebuilt when viewProj or grid size
        // changes, then reused for the whole pass (camera-independent; no
        // per-ray matrix math).
        if (farPointsW_ != gridW || farPointsH_ != gridH || viewProj != farProj_) {
            farPointsW_ = gridW;
            farPointsH_ = gridH;
            farProj_ = viewProj;
            farPoints_.resize(static_cast<size_t>(gridW) * gridH);
            for (int j = 0; j < gridH; ++j) {
                float v = (static_cast<float>(j) + 0.5f) / static_cast<float>(gridH);
                float clipY = 2.0f * v - 1.0f;

                for (int i = 0; i < gridW; ++i) {
                    float u = (static_cast<float>(i) + 0.5f) / static_cast<float>(gridW);
                    float clipX = 2.0f * u - 1.0f;

                    glm::vec4 farWorld = cachedInvVP_ * glm::vec4(clipX, clipY, 1.0f, 1.0f);
                    if (farWorld.w != 0.0f)
                        farPoints_[static_cast<size_t>(j) * gridW + i] = glm::vec3(farWorld) / farWorld.w;
                    else
                        farPoints_[static_cast<size_t>(j) * gridW + i] = glm::vec3(0.0f);
                }
            }
        }

        for (int j = 0; j < gridH; ++j) {
            size_t rowBase = static_cast<size_t>(j) * gridW;
            for (int i = 0; i < gridW; ++i) {
                glm::vec3 target = farPoints_[rowBase + i];
                glm::vec3 dir = target - cameraPos;
                float dist = glm::length(dir);
                if (dist < 0.001f) continue;
                dir /= dist;

                // Clamp to far plane distance
                float rayDist = std::min(dist, maxDist);

                traceRay(cameraPos, dir, rayDist, cs, OCCLUSION_EPSILON,
                         camGx, camGz, side, r, colGrid_, reachStamp_, reachEpoch_);
            }
        }

        lastOcclCamPos_ = cameraPos;
        lastOcclusionFingerprint_ = occlusionFingerprint;
        lastChunkCount_ = chunks.size();
        occlCacheValid_ = true;
    }

    void TerrainRenderer::render(FrameScene& scene, const std::vector<Chunk*>& chunks,
                                 const glm::mat4& viewProj, const glm::vec3& cameraPos,
                                 bool enableFrustumCulling,
                                 ChunkLookupFn lookupFn, void* lookupContext,
                                  double* outFrustumMs, double* outDrawMs,
                                  uint32_t* outVisibleChunks,
                                  uint32_t* outVisibleSubChunks,
                                  uint32_t* outOcclusionTested,
                                  uint32_t* outOcclusionRemoved,
                                  ChunkOcclusionGenFn occlusionGenFn,
                                  void* occlusionContext) {

        scene.camera.position = cameraPos;
        visibleBuf_.clear();
        visibleBuf_.reserve(chunks.size());
        std::vector<Chunk*>& visible = visibleBuf_;

        double frustumStart = TimeUtil::uptimeSeconds();

        uint32_t visibleSubCount = 0;

        if (enableFrustumCulling && !chunks.empty()) {
            // A chunk spans exactly `verticesPerAxis` blocks in world space
            // (spacing is 1.0, so the origin advances by that many blocks per
            // grid step). The old `- 1` made this 15 for a 16-wide chunk, which
            // put the camera in the wrong grid cell and misaligned the box.
            const float chunkSize = static_cast<float>(chunks[0]->getVerticesPerAxis());

            // The box tracks each chunk's real vertical extent instead of the
            // full 384-block column. A shared full-height box would intersect
            // almost every frustum and cull nothing; an all-air chunk collapses
            // to nothing at all and drops out here.
            auto boundsOf = [chunkSize](const Chunk* c) {
                const glm::vec3 origin = c->getWorldOrigin();
                const glm::vec3 mn(origin.x - FRUSTUM_MARGIN,
                                   origin.y + static_cast<float>(c->getMinHeight()),
                                   origin.z - FRUSTUM_MARGIN);
                const glm::vec3 mx(origin.x + chunkSize + FRUSTUM_MARGIN,
                                   origin.y + static_cast<float>(c->getMaxHeight()) + 1.0f,
                                   origin.z + chunkSize + FRUSTUM_MARGIN);
                return std::pair<glm::vec3, glm::vec3>(mn, mx);
            };

            Frustum frustum(viewProj);

            // Grid cell the camera sits in. The chunk containing it is never
            // culled: you cannot see past your own chunk, so rejecting it can
            // only ever remove geometry the camera is standing inside. Losing it
            // is also how the visible list could end up empty while chunks were
            // still loaded.
            const int camGx = static_cast<int>(std::floor(cameraPos.x / chunkSize));
            const int camGz = static_cast<int>(std::floor(cameraPos.z / chunkSize));

            for (Chunk* chunk : chunks) {
                if (chunk->getSubChunks().empty()) continue;
                if (!chunk->getMaxHeight()) continue;   // nothing but air

                auto [mn, mx] = boundsOf(chunk);
                const bool boxVisible = frustum.isVisible(mn, mx);

                // The chunk the camera stands in is never culled, however its box
                // happens to straddle the near plane.
                const bool isCameraChunk =
                    chunk->getGridPos().x == camGx && chunk->getGridPos().y == camGz;
                if (!isCameraChunk && !boxVisible) continue;

                visible.push_back(chunk);
                for (auto& sub : chunk->getSubChunks())
                    if (sub.indexCount > 0) visibleSubCount++;
            }

            std::sort(visible.begin(), visible.end(),
                [cameraPos, &boundsOf](Chunk* a, Chunk* b) {
                    glm::vec3 da = (boundsOf(a).first + boundsOf(a).second) * 0.5f - cameraPos;
                    glm::vec3 db = (boundsOf(b).first + boundsOf(b).second) * 0.5f - cameraPos;
                    return da.x * da.x + da.y * da.y + da.z * da.z <
                           db.x * db.x + db.y * db.y + db.z * db.z;
                });
        } else {
            for (Chunk* chunk : chunks) {
                if (chunk->getSubChunks().empty()) continue;
                visible.push_back(chunk);
                for (auto& sub : chunk->getSubChunks())
                    if (sub.indexCount > 0) visibleSubCount++;
            }
        }

        // Occlusion culling (screen-space ray coverage with DDA traversal)
        uint32_t occlusionTested = 0;
        uint32_t occlusionRemoved = 0;
        if (lookupFn && enableFrustumCulling && RendererSettings::get().enableOcclusionCulling && !visible.empty()) {
            // Same world-space width as the visibility pass above.
            const float cs = static_cast<float>(visible[0]->getVerticesPerAxis());
            float nearDist = cs * OCCLUSION_NEAR_FACTOR;

            uint64_t mutationGen = 0;
            if (lookupContext) {
                const World* world = static_cast<const World*>(lookupContext);
                mutationGen = world->getMutationGen();
            }

            computeFrustumVisibleChunks(cameraPos, viewProj, cs, lookupFn, lookupContext,
                                        chunks, mutationGen, occlusionGenFn, occlusionContext);

            int camGx = static_cast<int>(std::floor(cameraPos.x / cs));
            int camGz = static_cast<int>(std::floor(cameraPos.z / cs));

            filteredBuf_.clear();
            filteredBuf_.reserve(visible.size());
            for (Chunk* c : visible) {
                glm::vec3 d = (c->getWorldOrigin() + glm::vec3(cs * 0.5f, 0.0f, cs * 0.5f)) - cameraPos;
                if (d.x * d.x + d.y * d.y + d.z * d.z < nearDist * nearDist) {
                    filteredBuf_.push_back(c);
                    continue;
                }
                occlusionTested++;
                int cx = static_cast<int>(std::floor(c->getWorldOrigin().x / cs));
                int cz = static_cast<int>(std::floor(c->getWorldOrigin().z / cs));
                int dx = cx - camGx + gridR_;
                int dz = cz - camGz + gridR_;
                bool reached = (dx >= 0 && dx < gridSide_ && dz >= 0 && dz < gridSide_)
                    ? (reachStamp_[static_cast<size_t>(dz) * gridSide_ + static_cast<size_t>(dx)] == reachEpoch_)
                    : true;
                if (reached) {
                    filteredBuf_.push_back(c);
                } else {
                    occlusionRemoved++;
                }
            }
            visible.swap(filteredBuf_);
        }
        if (outOcclusionTested) *outOcclusionTested = occlusionTested;
        if (outOcclusionRemoved) *outOcclusionRemoved = occlusionRemoved;

        if (outFrustumMs)
            *outFrustumMs = (TimeUtil::uptimeSeconds() - frustumStart) * 1000.0;

        double drawStart = TimeUtil::uptimeSeconds();
        scene.terrain.draws.clear();
        // Always on for the world screen. It no longer selects between a sky and a
        // dim menu background (WorldBackground does that), so this just means "this
        // frame draws the world pass" -- true even with nothing to draw, because
        // the target still needs its sky-blue clear and depth.
        scene.terrain.renderTerrain = true;
        for (Chunk* c : visible) {
            uint32_t opaqueIndexCount = 0;
            uint32_t transparentIndexCount = 0;
            for (const auto& sub : c->getSubChunks()) {
                opaqueIndexCount += sub.indexCount;
                transparentIndexCount += sub.transparentIndexCount;
            }
            // A chunk can survive culling and still have no renderable geometry
            // (for example transparent-only water that was just removed).
            if (opaqueIndexCount == 0 && transparentIndexCount == 0) continue;

            scene.terrain.draws.push_back({
                makeChunkKey(c->getGridPos().x, c->getGridPos().y),
                c->getWorldOrigin(),
                opaqueIndexCount,
                transparentIndexCount});
        }
        if (outDrawMs)
            *outDrawMs = (TimeUtil::uptimeSeconds() - drawStart) * 1000.0;

        if (outVisibleChunks)
            *outVisibleChunks = static_cast<uint32_t>(visible.size());
        if (outVisibleSubChunks)
            *outVisibleSubChunks = visibleSubCount;
        scene.ui.enabled = true;
    }

} // namespace kc::engine
