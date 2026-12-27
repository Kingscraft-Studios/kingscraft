#include "engine/Core/World/Chunk/GreedyMesher.hpp"

#include "engine/Core/World/Chunk/ChunkMeshEmitter.hpp"
#include "engine/Core/World/Chunk/ChunkOcclusion.hpp"

#include <algorithm>
#include <bit>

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
        std::vector<uint8_t> mask;
        std::vector<uint8_t> transMask;
        std::vector<uint16_t> texIdx;
        std::vector<uint64_t> rowMasks;

        for (int dir = domain.dirStart; dir < domain.dirEnd; ++dir) {
            int na = kNormAxis[dir];
            int ns = kNormSign[dir];
            int ua = kUAxis[dir];
            int va = kVAxis[dir];

            int depthStart = (na == 1) ? ctx.yBase : 0;
            int depthEnd   = (na == 1) ? ctx.yEnd : ctx.N;
            int uDim       = (ua == 1) ? (ctx.yEnd - ctx.yBase) : ctx.N;
            int vDim       = (va == 1) ? (ctx.yEnd - ctx.yBase) : ctx.N;
            const bool useRowMasks = uDim <= 64;
            if (useRowMasks) rowMasks.resize(static_cast<size_t>(vDim));

            if (domain.gateOnly) {
                depthStart = (ns == 1) ? (ctx.N - 1) : 0;
                depthEnd = depthStart + 1;
            }

            for (int depth = depthStart; depth < depthEnd; ++depth) {
                size_t sliceSize = static_cast<size_t>(uDim) * vDim;
                transMask.resize(sliceSize);
                texIdx.resize(sliceSize);
                if (useRowMasks) {
                    std::fill(rowMasks.begin(), rowMasks.end(), 0);
                } else {
                    mask.resize(sliceSize);
                    std::fill(mask.begin(), mask.end(), 0);
                }

                auto addCell = [&](int u, int v) {
                    int coords[3] = {};
                    coords[na] = depth;
                    coords[ua] = u;
                    coords[va] = v;
                    if (ua == 1) coords[1] += ctx.yBase;
                    if (va == 1) coords[1] += ctx.yBase;

                    const MeshBlockCell& cell = ctx.getCell(coords[0], coords[1], coords[2]);
                    if (!cell.block() || !cell.isFullCube()) return;

                    const MeshBlockCell& neighbor = ctx.getCell(
                        coords[0] + kNx[dir], coords[1] + kNy[dir], coords[2] + kNz[dir]);

                    if (!neighbor.block()) {
                        // air: visible
                    } else if (neighbor.isFullCube()) {
                        // Phase 1 handles full/full only.
                        if (cell.isTransparent()) return;
                        if (!neighbor.isTransparent()) return;
                    } else {
                        // Full/non-full boundary is deferred to Phase 3.
                        return;
                    }

                    const Quad* quad = cell.info->faceQuads[dir];
                    if (!quad) return;

                    const int idx = v * uDim + u;
                    transMask[static_cast<size_t>(idx)] = static_cast<uint8_t>(cell.isTransparent());
                    texIdx[static_cast<size_t>(idx)] = cell.info->faceTextures[dir];
                    if (useRowMasks) rowMasks[static_cast<size_t>(v)] |= (uint64_t{1} << u);
                    else mask[static_cast<size_t>(idx)] = 1;
                };

                for (int v = 0; v < vDim; ++v) {
                    if (useRowMasks) {
                        int rowCoords[3] = {};
                        rowCoords[na] = depth;
                        rowCoords[va] = v;
                        if (ua == 1) rowCoords[1] += ctx.yBase;
                        if (va == 1) rowCoords[1] += ctx.yBase;
                        uint64_t candidates = ua == 0
                            ? ctx.getFullCubeXMask(rowCoords[1], rowCoords[2])
                            : ctx.getFullCubeZMask(rowCoords[0], rowCoords[1]);
                        while (candidates != 0) {
                            const int u = static_cast<int>(std::countr_zero(candidates));
                            candidates &= candidates - 1;
                            addCell(u, v);
                        }
                    } else {
                        for (int u = 0; u < uDim; ++u) addCell(u, v);
                    }
                }

                auto emitRect = [&](int u, int v, int rectW, int rectH,
                                    bool cellTrans, uint16_t cellTex) {
                    int basePos[3] = {};
                    basePos[na] = depth + (ns == 1 ? 1 : 0);
                    basePos[ua] = u;
                    basePos[va] = v;
                    if (na != 1) basePos[1] += ctx.yBase;

                    glm::vec3 baseLocal(static_cast<float>(basePos[0]), static_cast<float>(basePos[1]), static_cast<float>(basePos[2]));
                    glm::vec3 duVec = kAxisVec[ua] * static_cast<float>(rectW);
                    glm::vec3 dvVec = kAxisVec[va] * static_cast<float>(rectH);

                    ChunkMeshEmitter::greedyQuad(subChunk, cellTrans, dir, baseLocal, duVec, dvVec, rectW, rectH, cellTex);
                };

                if (useRowMasks) {
                    for (int v = 0; v < vDim; ++v) {
                        while (rowMasks[static_cast<size_t>(v)] != 0) {
                            const uint64_t row = rowMasks[static_cast<size_t>(v)];
                            const int u = static_cast<int>(std::countr_zero(row));
                            const int idx = v * uDim + u;
                            const uint16_t cellTex = texIdx[static_cast<size_t>(idx)];
                            const bool cellTrans = transMask[static_cast<size_t>(idx)] != 0;

                            int rectW = 1;
                            while (u + rectW < uDim &&
                                   (row & (uint64_t{1} << (u + rectW))) != 0) {
                                const int ri = v * uDim + u + rectW;
                                if (texIdx[static_cast<size_t>(ri)] != cellTex ||
                                    transMask[static_cast<size_t>(ri)] != static_cast<uint8_t>(cellTrans)) break;
                                ++rectW;
                            }

                            const uint64_t rectMask = rectW == 64
                                ? ~uint64_t{0}
                                : ((uint64_t{1} << rectW) - 1) << u;
                            int rectH = 1;
                            while (v + rectH < vDim &&
                                   (rowMasks[static_cast<size_t>(v + rectH)] & rectMask) == rectMask) {
                                bool sameKey = true;
                                const int nextRow = (v + rectH) * uDim;
                                for (int du = 0; du < rectW; ++du) {
                                    const int ri = nextRow + u + du;
                                    if (texIdx[static_cast<size_t>(ri)] != cellTex ||
                                        transMask[static_cast<size_t>(ri)] != static_cast<uint8_t>(cellTrans)) {
                                        sameKey = false;
                                        break;
                                    }
                                }
                                if (!sameKey) break;
                                ++rectH;
                            }

                            for (int dv = 0; dv < rectH; ++dv)
                                rowMasks[static_cast<size_t>(v + dv)] &= ~rectMask;

                            emitRect(u, v, rectW, rectH, cellTrans, cellTex);
                        }
                    }
                    continue;
                }

                for (int v = 0; v < vDim; ++v) {
                    for (int u = 0; u < uDim; ++u) {
                        int idx = v * uDim + u;
                        if (!mask[idx]) continue;

                        uint16_t cellTex = texIdx[idx];
                        bool cellTrans = transMask[idx];

                        int rectW = 1;
                        while (u + rectW < uDim) {
                            int ri = v * uDim + (u + rectW);
                            if (!mask[ri] || texIdx[ri] != cellTex || transMask[ri] != cellTrans) break;
                            rectW++;
                        }

                        int rectH = 1;
                        bool canExpand = true;
                        while (v + rectH < vDim && canExpand) {
                            for (int u2 = u; u2 < u + rectW; ++u2) {
                                int ri = (v + rectH) * uDim + u2;
                                if (!mask[ri] || texIdx[ri] != cellTex || transMask[ri] != cellTrans) {
                                    canExpand = false;
                                    break;
                                }
                            }
                            if (canExpand) rectH++;
                        }

                        for (int dv2 = 0; dv2 < rectH; ++dv2)
                            for (int du2 = 0; du2 < rectW; ++du2)
                                mask[(v + dv2) * uDim + (u + du2)] = 0;

                        emitRect(u, v, rectW, rectH, cellTrans, cellTex);
                    }
                }
            }
        }
    }

    void GreedyMesher::meshNonFullBlocks(const MeshContext& ctx, SubChunk& subChunk, int dirFilter) {
        if (!ctx.hasNonFullBlock) return;
        Domain domain = makeDomain(dirFilter);
        std::vector<FaceRect> occluders;
        std::vector<FaceRect> sameOccluders;
        std::vector<FaceRect> visibleScratch;
        std::vector<FaceRect> subtractScratch;

        auto emitForCoords = [&](int x, int y, int z) {
            const MeshBlockCell& cell = ctx.getCell(x, y, z);
            const Block* block = cell.block();
            if (!block || cell.isFullCube()) return;

            const auto& model = block->getModel();
            const glm::vec3 blockLocal(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
            bool transparent = cell.isTransparent();
            uint32_t baseTex = block->getTextureBaseOffset();

            for (const auto& el : model.getElements()) {
                for (const auto& q : el.quads) {
                    if (domain.gateOnly && q.face != kFaceDirs[domain.gateDir]) continue;

                    bool onBoundary = onBoundaryForFace(el, q.face);
                    glm::ivec3 noff = neighborOffset(q.face);
                    const MeshBlockCell& neighbor = onBoundary
                        ? ctx.getCell(x + noff.x, y + noff.y, z + noff.z)
                        : ctx.getCell(x, y, z);

                    // Full/non-full boundary is deferred to Phase 3.
                    if (onBoundary && neighbor.block() && neighbor.isFullCube()) continue;

                    occluders.clear();
                    if (!transparent) {
                        // Phase 2: cull only fully-covered areas by non-full neighbors.
                        if (onBoundary && neighbor.block() && !neighbor.isFullCube()) {
                            collectNeighborOccluders(neighbor, q.face, occluders);
                        }
                        collectSameBlockOccluders(el, q, model, sameOccluders);
                        occluders.insert(occluders.end(), sameOccluders.begin(), sameOccluders.end());
                    }

                    // The emitter subtracts these rectangles and emits only the
                    // visible pieces. This applies both same-block occlusion
                    // and partial coverage from adjacent non-full models.
                    ChunkMeshEmitter::elementQuadClipped(
                        subChunk, transparent, blockLocal, el, q, model, baseTex,
                        occluders, visibleScratch, subtractScratch);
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
        if (!ctx.hasNonFullBlockInNeighborhood) return;
        Domain domain = makeDomain(dirFilter);
        std::vector<FaceRect> visible;
        std::vector<FaceRect> subtractScratch;
        std::vector<FaceRect> neighborOccluders;
        std::vector<FaceRect> sameOccluders;
        std::vector<FaceRect> occluders;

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
                        const MeshBlockCell& cell = ctx.getCell(x, y, z);
                        const Block* block = cell.block();
                        if (!block) continue;
                        const MeshBlockCell& neighbor = ctx.getCell(
                            x + kNx[dir], y + kNy[dir], z + kNz[dir]);
                        if (!neighbor.block()) continue;

                        bool selfFull = cell.isFullCube();
                        bool neighFull = neighbor.isFullCube();
                        if (selfFull == neighFull) continue;

                        // Case A: full cube face against non-full neighbor.
                        if (selfFull && !neighFull) {
                            const Quad* quad = cell.info->faceQuads[dir];
                            if (!quad) continue;

                            visible.clear();
                            if (neighbor.isTransparent()) {
                                visible.push_back({0, 0, 16, 16});
                            } else {
                                collectNeighborOccluders(neighbor, kFaceDirs[dir], neighborOccluders);
                                subtractRects({0, 0, 16, 16}, neighborOccluders,
                                              visible, subtractScratch);
                            }
                            if (visible.empty()) continue;

                            uint16_t tex = cell.info->faceTextures[dir];
                            glm::vec3 blockLocal((float)x, (float)y, (float)z);
                            for (const auto& r : visible) {
                                ChunkMeshEmitter::fullCubeFaceRect(
                                    subChunk, cell.isTransparent(), dir, blockLocal, r, tex);
                            }
                        }

                        // Case B: non-full face against full cube neighbor.
                        if (!selfFull && neighFull) {
                            if (cell.isTransparent()) continue;

                            const auto& model = block->getModel();
                            glm::vec3 blockLocal((float)x, (float)y, (float)z);
                            collectNeighborOccluders(neighbor, kFaceDirs[dir], neighborOccluders);
                            for (const auto& el : model.getElements()) {
                                for (const auto& q : el.quads) {
                                    if (q.face != kFaceDirs[dir]) continue;
                                    if (!onBoundaryForFace(el, q.face)) continue;
                                    occluders.assign(neighborOccluders.begin(), neighborOccluders.end());
                                    collectSameBlockOccluders(el, q, model, sameOccluders);
                                    occluders.insert(occluders.end(), sameOccluders.begin(), sameOccluders.end());
                                    ChunkMeshEmitter::elementQuadClipped(
                                        subChunk, false, blockLocal, el, q, model,
                                        block->getTextureBaseOffset(), occluders,
                                        visible, subtractScratch);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

} // namespace kc::engine
