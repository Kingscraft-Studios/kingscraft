#include "engine/Core/World/Chunk/GreedyMesher.hpp"

#include "engine/Core/World/Chunk/ChunkMeshEmitter.hpp"
#include "engine/Core/World/Chunk/ChunkOcclusion.hpp"

namespace kc::engine {
namespace {

    struct Domain {
        int dirStart = 0;
        int dirEnd = 6;
        bool gateOnly = false;
        int gateDir = -1;

        static Domain all() { return {}; }
        static Domain gate(int dir) { return Domain{dir, dir + 1, true, dir}; }
    };

    Domain makeDomain(int dirFilter) {
        return dirFilter < 0 ? Domain::all() : Domain::gate(dirFilter);
    }

    bool onBoundaryForFace(const Element& el, FaceDir face) {
        switch (face) {
            case FaceDir::PosX: return el.to.x == 16;
            case FaceDir::NegX: return el.from.x == 0;
            case FaceDir::PosY: return el.to.y == 16;
            case FaceDir::NegY: return el.from.y == 0;
            case FaceDir::PosZ: return el.to.z == 16;
            case FaceDir::NegZ: return el.from.z == 0;
        }
        return false;
    }

    glm::ivec3 neighborOffset(FaceDir face) {
        switch (face) {
            case FaceDir::PosX: return {1, 0, 0};
            case FaceDir::NegX: return {-1, 0, 0};
            case FaceDir::PosY: return {0, 1, 0};
            case FaceDir::NegY: return {0, -1, 0};
            case FaceDir::PosZ: return {0, 0, 1};
            case FaceDir::NegZ: return {0, 0, -1};
        }
        return {0, 0, 0};
    }

} // namespace

    void GreedyMesher::meshFullCubes(const MeshContext& ctx, SubChunk& subChunk, int dirFilter) {
        Domain domain = makeDomain(dirFilter);

        for (int dir = domain.dirStart; dir < domain.dirEnd; ++dir) {
            int na = kNormAxis[dir];
            int ns = kNormSign[dir];
            int ua = kUAxis[dir];
            int va = kVAxis[dir];

            int depthStart = (na == 1) ? ctx.yBase : 0;
            int depthEnd   = (na == 1) ? ctx.yEnd : ctx.N;
            int uDim       = (ua == 1) ? (ctx.yEnd - ctx.yBase) : ctx.N;
            int vDim       = (va == 1) ? (ctx.yEnd - ctx.yBase) : ctx.N;

            if (domain.gateOnly) {
                depthStart = (ns == 1) ? (ctx.N - 1) : 0;
                depthEnd = depthStart + 1;
            }

            for (int depth = depthStart; depth < depthEnd; ++depth) {
                size_t sliceSize = static_cast<size_t>(uDim) * vDim;
                std::vector<bool> mask(sliceSize, false);
                std::vector<bool> transMask(sliceSize, false);
                std::vector<uint16_t> texIdx(sliceSize, 0);

                for (int v = 0; v < vDim; ++v) {
                    for (int u = 0; u < uDim; ++u) {
                        int coords[3] = {};
                        coords[na] = depth;
                        coords[ua] = u;
                        coords[va] = v;
                        if (ua == 1) coords[1] += ctx.yBase;
                        if (va == 1) coords[1] += ctx.yBase;

                        uint64_t blockId = ctx.getBlock(coords[0], coords[1], coords[2]);
                        if (blockId == 0 || !ctx.info.isFullCube(blockId)) continue;

                        bool selfTrans = ctx.info.isTransparent(blockId);
                        uint64_t neighbor = ctx.getBlock(coords[0] + kNx[dir], coords[1] + kNy[dir], coords[2] + kNz[dir]);

                        if (neighbor == 0) {
                            // air: visible
                        } else if (ctx.info.isFullCube(neighbor)) {
                            // Phase 1 handles full/full only.
                            if (selfTrans) continue;
                            if (!ctx.info.isTransparent(neighbor)) continue;
                        } else {
                            // Full/non-full boundary is deferred to Phase 3.
                            continue;
                        }

                        auto block = ctx.registry.getShared(blockId);
                        if (!block) continue;
                        const Quad* quad = block->getModel().findQuad(kFaceDirs[dir]);
                        if (!quad) continue;

                        int idx = v * uDim + u;
                        mask[idx] = true;
                        transMask[idx] = selfTrans;
                        texIdx[idx] = static_cast<uint16_t>(block->getTextureBaseOffset() + quad->tileIndex);
                    }
                }

                std::vector<bool> visited(sliceSize, false);
                for (int v = 0; v < vDim; ++v) {
                    for (int u = 0; u < uDim; ++u) {
                        int idx = v * uDim + u;
                        if (!mask[idx] || visited[idx]) continue;

                        uint16_t cellTex = texIdx[idx];
                        bool cellTrans = transMask[idx];

                        int rectW = 1;
                        while (u + rectW < uDim) {
                            int ri = v * uDim + (u + rectW);
                            if (!mask[ri] || visited[ri] || texIdx[ri] != cellTex || transMask[ri] != cellTrans) break;
                            rectW++;
                        }

                        int rectH = 1;
                        bool canExpand = true;
                        while (v + rectH < vDim && canExpand) {
                            for (int u2 = u; u2 < u + rectW; ++u2) {
                                int ri = (v + rectH) * uDim + u2;
                                if (!mask[ri] || visited[ri] || texIdx[ri] != cellTex || transMask[ri] != cellTrans) {
                                    canExpand = false;
                                    break;
                                }
                            }
                            if (canExpand) rectH++;
                        }

                        for (int dv2 = 0; dv2 < rectH; ++dv2)
                            for (int du2 = 0; du2 < rectW; ++du2)
                                visited[(v + dv2) * uDim + (u + du2)] = true;

                        int basePos[3] = {};
                        basePos[na] = depth + (ns == 1 ? 1 : 0);
                        basePos[ua] = u;
                        basePos[va] = v;
                        if (na != 1) basePos[1] += ctx.yBase;

                        glm::vec3 baseLocal(static_cast<float>(basePos[0]), static_cast<float>(basePos[1]), static_cast<float>(basePos[2]));
                        glm::vec3 duVec = kAxisVec[ua] * static_cast<float>(rectW);
                        glm::vec3 dvVec = kAxisVec[va] * static_cast<float>(rectH);

                        ChunkMeshEmitter::greedyQuad(subChunk, cellTrans, dir, baseLocal, duVec, dvVec, rectW, rectH, cellTex);
                    }
                }
            }
        }
    }

    void GreedyMesher::meshNonFullBlocks(const MeshContext& ctx, SubChunk& subChunk, int dirFilter) {
        Domain domain = makeDomain(dirFilter);

        auto emitForCoords = [&](int x, int y, int z) {
            uint64_t blockId = ctx.getBlock(x, y, z);
            if (blockId == 0 || ctx.info.isFullCube(blockId)) return;

            auto block = ctx.registry.getShared(blockId);
            if (!block) return;

            const auto& model = block->getModel();
            const glm::vec3 blockLocal(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
            bool transparent = block->isTransparent();
            uint32_t baseTex = block->getTextureBaseOffset();

            for (const auto& el : model.getElements()) {
                for (const auto& q : el.quads) {
                    if (domain.gateOnly && q.face != kFaceDirs[domain.gateDir]) continue;

                    bool onBoundary = onBoundaryForFace(el, q.face);
                    glm::ivec3 noff = neighborOffset(q.face);
                    uint64_t neighbor = onBoundary ? ctx.getBlock(x + noff.x, y + noff.y, z + noff.z) : 0;

                    // Full/non-full boundary is deferred to Phase 3.
                    if (onBoundary && neighbor != 0 && ctx.info.isFullCube(neighbor)) continue;

                    std::vector<FaceRect> occluders;
                    if (!transparent) {
                        // Phase 2: cull only fully-covered areas by non-full neighbors.
                        if (onBoundary && neighbor != 0 && !ctx.info.isFullCube(neighbor)) {
                            occluders = collectNeighborOccluders(ctx, neighbor, q.face);
                        }
                        auto same = collectSameBlockOccluders(el, q, model);
                        occluders.insert(occluders.end(), same.begin(), same.end());
                    }

                    // The emitter subtracts these rectangles and emits only the
                    // visible pieces. This applies both same-block occlusion
                    // and partial coverage from adjacent non-full models.
                    ChunkMeshEmitter::elementQuadClipped(
                        subChunk, transparent, blockLocal, el, q, model, baseTex, occluders);
                }
            }
        };

        if (domain.gateOnly) {
            int na = kNormAxis[domain.gateDir];
            int ns = kNormSign[domain.gateDir];
            int ua = kUAxis[domain.gateDir];
            int va = kVAxis[domain.gateDir];
            int uDim = (ua == 1) ? (ctx.yEnd - ctx.yBase) : ctx.N;
            int vDim = (va == 1) ? (ctx.yEnd - ctx.yBase) : ctx.N;
            int depth = (ns == 1) ? (ctx.N - 1) : 0;
            for (int v = 0; v < vDim; ++v) {
                for (int u = 0; u < uDim; ++u) {
                    int coords[3] = {};
                    coords[na] = depth;
                    coords[ua] = u;
                    coords[va] = v;
                    if (ua == 1) coords[1] += ctx.yBase;
                    if (va == 1) coords[1] += ctx.yBase;
                    emitForCoords(coords[0], coords[1], coords[2]);
                }
            }
            return;
        }

        for (int y = ctx.yBase; y < ctx.yEnd; ++y) {
            for (int z = 0; z < ctx.N; ++z) {
                for (int x = 0; x < ctx.N; ++x) {
                    emitForCoords(x, y, z);
                }
            }
        }
    }

    void GreedyMesher::meshFullNonFullBoundaries(const MeshContext& ctx, SubChunk& subChunk, int dirFilter) {
        Domain domain = makeDomain(dirFilter);

        for (int dir = domain.dirStart; dir < domain.dirEnd; ++dir) {
            int na = kNormAxis[dir];
            int ns = kNormSign[dir];
            int ua = kUAxis[dir];
            int va = kVAxis[dir];
            int depthStart = (na == 1) ? ctx.yBase : 0;
            int depthEnd   = (na == 1) ? ctx.yEnd : ctx.N;
            int uDim       = (ua == 1) ? (ctx.yEnd - ctx.yBase) : ctx.N;
            int vDim       = (va == 1) ? (ctx.yEnd - ctx.yBase) : ctx.N;

            if (domain.gateOnly) {
                depthStart = (ns == 1) ? (ctx.N - 1) : 0;
                depthEnd = depthStart + 1;
            }

            for (int depth = depthStart; depth < depthEnd; ++depth) {
                for (int v = 0; v < vDim; ++v) {
                    for (int u = 0; u < uDim; ++u) {
                        int coords[3] = {};
                        coords[na] = depth;
                        coords[ua] = u;
                        coords[va] = v;
                        if (ua == 1) coords[1] += ctx.yBase;
                        if (va == 1) coords[1] += ctx.yBase;

                        int x = coords[0], y = coords[1], z = coords[2];
                        uint64_t blockId = ctx.getBlock(x, y, z);
                        if (blockId == 0) continue;
                        uint64_t neighbor = ctx.getBlock(x + kNx[dir], y + kNy[dir], z + kNz[dir]);
                        if (neighbor == 0) continue;

                        bool selfFull = ctx.info.isFullCube(blockId);
                        bool neighFull = ctx.info.isFullCube(neighbor);
                        if (selfFull == neighFull) continue;

                        // Case A: full cube face against non-full neighbor.
                        if (selfFull && !neighFull) {
                            auto block = ctx.registry.getShared(blockId);
                            if (!block) continue;
                            const Quad* quad = block->getModel().findQuad(kFaceDirs[dir]);
                            if (!quad) continue;

                            std::vector<FaceRect> visible;
                            if (ctx.info.isTransparent(neighbor)) {
                                visible.push_back({0, 0, 16, 16});
                            } else {
                                visible = subtractRects({0, 0, 16, 16}, collectNeighborOccluders(ctx, neighbor, kFaceDirs[dir]));
                            }
                            if (visible.empty()) continue;

                            uint16_t tex = static_cast<uint16_t>(block->getTextureBaseOffset() + quad->tileIndex);
                            glm::vec3 blockLocal((float)x, (float)y, (float)z);
                            for (const auto& r : visible) {
                                ChunkMeshEmitter::fullCubeFaceRect(
                                    subChunk, ctx.info.isTransparent(blockId), dir, blockLocal, r, tex);
                            }
                        }

                        // Case B: non-full face against full cube neighbor.
                        if (!selfFull && neighFull) {
                            auto block = ctx.registry.getShared(blockId);
                            if (!block || block->isTransparent()) continue;

                            const auto& model = block->getModel();
                            glm::vec3 blockLocal((float)x, (float)y, (float)z);
                            std::vector<FaceRect> baseOcc = collectNeighborOccluders(ctx, neighbor, kFaceDirs[dir]);
                            for (const auto& el : model.getElements()) {
                                for (const auto& q : el.quads) {
                                    if (q.face != kFaceDirs[dir]) continue;
                                    if (!onBoundaryForFace(el, q.face)) continue;
                                    std::vector<FaceRect> occluders = baseOcc;
                                    auto same = collectSameBlockOccluders(el, q, model);
                                    occluders.insert(occluders.end(), same.begin(), same.end());
                                    ChunkMeshEmitter::elementQuadClipped(subChunk, false, blockLocal, el, q, model, block->getTextureBaseOffset(), occluders);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

} // namespace kc::engine
