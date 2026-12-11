#include "engine/Core/World/Chunk/ChunkMesher.hpp"
#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/World/Chunk/BlockGrid.hpp"
#include <glm/glm.hpp>
#include <algorithm>
#include <unordered_map>

namespace kc::engine {

namespace {
    // Face direction metadata
    // dir: 0=PosY, 1=NegY, 2=PosZ, 3=NegZ, 4=PosX, 5=NegX
    constexpr int normAxis[6] = {1, 1, 2, 2, 0, 0};
    constexpr int normSign[6] = {1, -1, 1, -1, 1, -1};
    constexpr int uAxis[6] = {0, 0, 0, 0, 2, 2};
    constexpr int vAxis[6] = {2, 2, 1, 1, 1, 1};

    constexpr int nx[6] = { 0,  0,  0,  0,  1, -1};
    constexpr int ny[6] = { 1, -1,  0,  0,  0,  0};
    constexpr int nz[6] = { 0,  0,  1, -1,  0,  0};

    constexpr FaceDir faceDirs[6] = {
        FaceDir::PosY, FaceDir::NegY,
        FaceDir::PosZ, FaceDir::NegZ,
        FaceDir::PosX, FaceDir::NegX
    };

    constexpr glm::vec3 axisVec[3] = {
        glm::vec3(1, 0, 0),
        glm::vec3(0, 1, 0),
        glm::vec3(0, 0, 1)
    };

    // Precomputed: true when cross(uAxis, vAxis) dot outward > 0
    // (triangle would be CCW from outside → back face → needs reversal)
    constexpr bool reverseWinding[6] = {
        false,  // dir 0 (PosY): cross(X, Z) = -Y, outward = +Y, dot < 0 → CW → keep
        true,   // dir 1 (NegY): cross(X, Z) = -Y, outward = -Y, dot > 0 → CCW → flip
        true,   // dir 2 (PosZ): cross(X, Y) = +Z, outward = +Z, dot > 0 → CCW → flip
        false,  // dir 3 (NegZ): cross(X, Y) = +Z, outward = -Z, dot < 0 → CW → keep
        false,  // dir 4 (PosX): cross(Z, Y) = -X, outward = +X, dot < 0 → CW → keep
        true    // dir 5 (NegX): cross(Z, Y) = -X, outward = -X, dot > 0 → CCW → flip
    };

    // Cheap per-block-id transparency query, rebuilt once per mesh call from
    // the registry (a small, fixed set of registered blocks). Lets the cull
    // predicate decide visibility from ids alone in the inner loop, so the
    // comparatively expensive shared-ptr registry lookup only runs for faces
    // that actually emit.
    class BlockTransparencyTable {
    public:
        void build() {
            flags_.clear();
            Registry<Block>::getRegistry().forEach([this](uint64_t encoded, const Block& block) {
                flags_.emplace(encoded, block.isTransparent());
            });
        }
        bool isTransparent(uint64_t encoded) const {
            auto it = flags_.find(encoded);
            return it != flags_.end() && it->second;
        }

    private:
        std::unordered_map<uint64_t, bool> flags_;
    };

    // Appends one merged quad (4 vertices + 6 indices) to the requested stream.
    // Opaque blocks land in subChunk.vertices/indices, transparent blocks in
    // subChunk.transparentVertices/transparentIndices; the GPU keeps two buffer
    // pairs so the transparent pass can blend at 60% with depth writes off.
    void appendQuad(
        SubChunk& subChunk,
        bool isTransparent,
        int dir,
        const glm::vec3& baseLocal,
        const glm::vec3& du,
        const glm::vec3& dv,
        const int8_t uvs[4][2],
        uint16_t cellTex)
    {
        auto& vertices = isTransparent ? subChunk.transparentVertices : subChunk.vertices;
        auto& indices  = isTransparent ? subChunk.transparentIndices  : subChunk.indices;

        glm::vec3 localCorners[4] = {
            baseLocal,
            baseLocal + du,
            baseLocal + du + dv,
            baseLocal + dv
        };

        int baseVertex = static_cast<int>(vertices.size());

        for (int vi = 0; vi < 4; ++vi) {
            vertices.push_back(ChunkVertex::make(
                static_cast<uint32_t>(localCorners[vi].x),
                static_cast<uint32_t>(localCorners[vi].y),
                static_cast<uint32_t>(localCorners[vi].z),
                static_cast<uint32_t>(dir),
                uvs[vi][0],
                uvs[vi][1],
                cellTex));
        }

        if (reverseWinding[dir]) {
            indices.push_back(static_cast<uint16_t>(baseVertex));
            indices.push_back(static_cast<uint16_t>(baseVertex + 2));
            indices.push_back(static_cast<uint16_t>(baseVertex + 1));
            indices.push_back(static_cast<uint16_t>(baseVertex));
            indices.push_back(static_cast<uint16_t>(baseVertex + 3));
            indices.push_back(static_cast<uint16_t>(baseVertex + 2));
        } else {
            indices.push_back(static_cast<uint16_t>(baseVertex));
            indices.push_back(static_cast<uint16_t>(baseVertex + 1));
            indices.push_back(static_cast<uint16_t>(baseVertex + 2));
            indices.push_back(static_cast<uint16_t>(baseVertex));
            indices.push_back(static_cast<uint16_t>(baseVertex + 2));
            indices.push_back(static_cast<uint16_t>(baseVertex + 3));
        }
    }
}

void ChunkMesher::generateSubChunk(
    SubChunk& subChunk,
    const BlockGrid& blockGrid,
    int N, int height,
    int yBase,
    const std::vector<uint64_t>* edgePosX,
    const std::vector<uint64_t>* edgeNegX,
    const std::vector<uint64_t>* edgePosZ,
    const std::vector<uint64_t>* edgeNegZ)
{
    const auto& blockIdsDense = blockGrid.getDenseData();
    auto& vertices = subChunk.vertices;
    auto& indices = subChunk.indices;
    auto& transparentVertices = subChunk.transparentVertices;
    auto& transparentIndices = subChunk.transparentIndices;
    vertices.clear();
    indices.clear();
    transparentVertices.clear();
    transparentIndices.clear();
    subChunk.indexCount = 0;
    subChunk.transparentIndexCount = 0;

    int yEnd = std::min(yBase + static_cast<int>(SUBCHUNK_H), height);
    if (yBase >= height) return;

    auto& registry = Registry<Block>::getRegistry();

    BlockTransparencyTable transparency;
    transparency.build();

    auto getBlock = [&](int x, int y, int z) -> uint64_t {
        if (y < 0 || y >= height)
            return 0;
        if (x < 0) {
            if (edgeNegX) return (*edgeNegX)[static_cast<size_t>(y) * N + z];
            return 0;
        }
        if (x >= N) {
            if (edgePosX) return (*edgePosX)[static_cast<size_t>(y) * N + z];
            return 0;
        }
        if (z < 0) {
            if (edgeNegZ) return (*edgeNegZ)[static_cast<size_t>(y) * N + x];
            return 0;
        }
        if (z >= N) {
            if (edgePosZ) return (*edgePosZ)[static_cast<size_t>(y) * N + x];
            return 0;
        }
        if (!blockIdsDense.empty()) {
            return blockIdsDense[static_cast<size_t>(y) * N * N + z * N + x];
        }
        return blockGrid.get(Location(x, y, z));
    };

    for (int dir = 0; dir < 6; ++dir) {
        int na = normAxis[dir];
        int ns = normSign[dir];
        int ua = uAxis[dir];
        int va = vAxis[dir];

        int depthStart = (na == 1) ? yBase : 0;
        int depthEnd   = (na == 1) ? yEnd : N;
        int uDim       = (ua == 1) ? (yEnd - yBase) : N;
        int vDim       = (va == 1) ? (yEnd - yBase) : N;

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

                    if (ua == 1) coords[1] += yBase;
                    if (va == 1) coords[1] += yBase;

                    uint64_t blockId = getBlock(coords[0], coords[1], coords[2]);
                    if (blockId == 0) continue;

                    // General opaque/transparent culling. An opaque block emits
                    // its face unless the neighbor is opaque (unknown blocks
                    // count as opaque), so lakebeds and banks stay visible
                    // through water. A transparent block only emits against air,
                    // so interior water–water and water–solid faces are removed.
                    // Both tests use the cheap id→transparency table so no
                    // registry lookup happens for culled faces.
                    bool selfTrans = transparency.isTransparent(blockId);
                    uint64_t neighbor = getBlock(coords[0] + nx[dir], coords[1] + ny[dir], coords[2] + nz[dir]);
                    if (selfTrans) {
                        if (neighbor != 0) continue;
                    } else {
                        if (neighbor != 0 && !transparency.isTransparent(neighbor)) continue;
                    }

                    auto block = registry.getShared(blockId);
                    if (!block) continue;

                    const Quad* quad = block->getModel().findQuad(faceDirs[dir]);
                    if (!quad) continue;

                    uint16_t gti = static_cast<uint16_t>(block->getTextureBaseOffset() + quad->tileIndex);
                    int idx = v * uDim + u;
                    mask[idx] = true;
                    transMask[idx] = selfTrans;
                    texIdx[idx] = gti;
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

                    for (int dv = 0; dv < rectH; ++dv) {
                        for (int du = 0; du < rectW; ++du) {
                            visited[(v + dv) * uDim + (u + du)] = true;
                        }
                    }

                    int basePos[3] = {};
                    basePos[na] = depth + (ns == 1 ? 1 : 0);
                    basePos[ua] = u;
                    basePos[va] = v;

                    if (na != 1) basePos[1] += yBase;

                    glm::vec3 baseLocal(
                        static_cast<float>(basePos[0]),
                        static_cast<float>(basePos[1]),
                        static_cast<float>(basePos[2])
                    );

                    glm::vec3 du = axisVec[ua] * static_cast<float>(rectW);
                    glm::vec3 dv = axisVec[va] * static_cast<float>(rectH);

                    int8_t uvs[4][2] = {
                        {0, static_cast<int8_t>(rectH)},
                        {static_cast<int8_t>(rectW), static_cast<int8_t>(rectH)},
                        {static_cast<int8_t>(rectW), 0},
                        {0, 0}
                    };

                    appendQuad(subChunk, cellTrans, dir, baseLocal, du, dv, uvs, cellTex);
                }
            }
        }
    }

    subChunk.indexCount = static_cast<uint32_t>(indices.size());
    subChunk.transparentIndexCount = static_cast<uint32_t>(transparentIndices.size());
}

void ChunkMesher::emitGateFaces(
    SubChunk& subChunk,
    const BlockGrid& blockGrid,
    int N, int height,
    int yBase,
    int gate,
    const std::vector<uint64_t>* edgePosX,
    const std::vector<uint64_t>* edgeNegX,
    const std::vector<uint64_t>* edgePosZ,
    const std::vector<uint64_t>* edgeNegZ)
{
    const auto& blockIdsDense = blockGrid.getDenseData();
    if (gate < 2 || gate > 5) return;

    int yEnd = std::min(yBase + static_cast<int>(SUBCHUNK_H), height);
    if (yBase >= height) return;

    auto& registry = Registry<Block>::getRegistry();

    BlockTransparencyTable transparency;
    transparency.build();

    auto getBlock = [&](int x, int y, int z) -> uint64_t {
        if (y < 0 || y >= height)
            return 0;
        if (x < 0) {
            if (edgeNegX) return (*edgeNegX)[static_cast<size_t>(y) * N + z];
            return 0;
        }
        if (x >= N) {
            if (edgePosX) return (*edgePosX)[static_cast<size_t>(y) * N + z];
            return 0;
        }
        if (z < 0) {
            if (edgeNegZ) return (*edgeNegZ)[static_cast<size_t>(y) * N + x];
            return 0;
        }
        if (z >= N) {
            if (edgePosZ) return (*edgePosZ)[static_cast<size_t>(y) * N + x];
            return 0;
        }
        if (!blockIdsDense.empty()) {
            return blockIdsDense[static_cast<size_t>(y) * N * N + z * N + x];
        }
        return blockGrid.get(Location(x, y, z));
    };

    int na = normAxis[gate];
    int ns = normSign[gate];
    int ua = uAxis[gate];
    int va = vAxis[gate];

    int uDim = (ua == 1) ? (yEnd - yBase) : N;
    int vDim = (va == 1) ? (yEnd - yBase) : N;
    int depth = (ns == 1) ? (N - 1) : 0;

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

            if (ua == 1) coords[1] += yBase;
            if (va == 1) coords[1] += yBase;

            uint64_t blockId = getBlock(coords[0], coords[1], coords[2]);
            if (blockId == 0) continue;

            // Same general culling predicate as generateSubChunk (see there).
            bool selfTrans = transparency.isTransparent(blockId);
            uint64_t neighbor = getBlock(coords[0] + nx[gate], coords[1] + ny[gate], coords[2] + nz[gate]);
            if (selfTrans) {
                if (neighbor != 0) continue;
            } else {
                if (neighbor != 0 && !transparency.isTransparent(neighbor)) continue;
            }

            auto block = registry.getShared(blockId);
            if (!block) continue;

            const Quad* quad = block->getModel().findQuad(faceDirs[gate]);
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

            for (int dv = 0; dv < rectH; ++dv) {
                for (int du = 0; du < rectW; ++du) {
                    visited[(v + dv) * uDim + (u + du)] = true;
                }
            }

            int basePos[3] = {};
            basePos[na] = depth + (ns == 1 ? 1 : 0);
            basePos[ua] = u;
            basePos[va] = v;

            if (na != 1) basePos[1] += yBase;

            glm::vec3 baseLocal(
                static_cast<float>(basePos[0]),
                static_cast<float>(basePos[1]),
                static_cast<float>(basePos[2])
            );

            glm::vec3 du = axisVec[ua] * static_cast<float>(rectW);
            glm::vec3 dv = axisVec[va] * static_cast<float>(rectH);

            int8_t uvs[4][2] = {
                {0, static_cast<int8_t>(rectH)},
                {static_cast<int8_t>(rectW), static_cast<int8_t>(rectH)},
                {static_cast<int8_t>(rectW), 0},
                {0, 0}
            };

            appendQuad(subChunk, cellTrans, gate, baseLocal, du, dv, uvs, cellTex);
        }
    }

    subChunk.indexCount = static_cast<uint32_t>(subChunk.indices.size());
    subChunk.transparentIndexCount = static_cast<uint32_t>(subChunk.transparentIndices.size());
}

void ChunkMesher::generateSubChunk(
    SubChunk& subChunk,
    const std::vector<uint64_t>& blockIds,
    int N, int height,
    int yBase,
    const std::vector<uint64_t>* edgePosX,
    const std::vector<uint64_t>* edgeNegX,
    const std::vector<uint64_t>* edgePosZ,
    const std::vector<uint64_t>* edgeNegZ)
{
    BlockGrid tmp(N, height);
    if (!blockIds.empty()) {
        const size_t expected = static_cast<size_t>(N) * static_cast<size_t>(height) * static_cast<size_t>(N);
        tmp.getDenseData() = blockIds;
        if (tmp.getDenseData().size() > expected) tmp.getDenseData().resize(expected);
    }
    generateSubChunk(subChunk, tmp, N, height, yBase, edgePosX, edgeNegX, edgePosZ, edgeNegZ);
}

void ChunkMesher::emitGateFaces(
    SubChunk& subChunk,
    const std::vector<uint64_t>& blockIds,
    int N, int height,
    int yBase,
    int gate,
    const std::vector<uint64_t>* edgePosX,
    const std::vector<uint64_t>* edgeNegX,
    const std::vector<uint64_t>* edgePosZ,
    const std::vector<uint64_t>* edgeNegZ) {
    BlockGrid tmp(N, height);
    if (!blockIds.empty()) {
        const size_t expected = static_cast<size_t>(N) * static_cast<size_t>(height) * static_cast<size_t>(N);
        tmp.getDenseData() = blockIds;
        if (tmp.getDenseData().size() > expected) tmp.getDenseData().resize(expected);
    }
    emitGateFaces(subChunk, tmp, N, height, yBase, gate, edgePosX, edgeNegX, edgePosZ, edgeNegZ);
}

} // namespace kc::engine