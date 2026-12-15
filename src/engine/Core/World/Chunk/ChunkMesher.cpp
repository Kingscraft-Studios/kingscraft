#include "engine/Core/World/Chunk/ChunkMesher.hpp"
#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/World/Chunk/BlockGrid.hpp"
#include <glm/glm.hpp>
#include <algorithm>
#include <unordered_map>
#include <cmath>
#include <functional>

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

    // Winding for full-cube greedy quads built from (base, du, dv) with the
    // axis conventions above. true => reverse the default triangle order.
    constexpr bool reverseWinding[6] = {
        false,  // PosY
        true,   // NegY
        true,   // PosZ
        false,  // NegZ
        false,  // PosX
        true    // NegX
    };

    class BlockInfoTable {
    public:
        void build() {
            transparent_.clear();
            fullCube_.clear();
            Registry<Block>::getRegistry().forEach([this](uint64_t encoded, const Block& block) {
                transparent_.emplace(encoded, block.isTransparent());
                fullCube_.emplace(encoded, block.getModel().isFullCube());
            });
        }
        bool isTransparent(uint64_t encoded) const {
            auto it = transparent_.find(encoded);
            return it != transparent_.end() && it->second;
        }
        bool isFullCube(uint64_t encoded) const {
            auto it = fullCube_.find(encoded);
            return it != fullCube_.end() && it->second;
        }

    private:
        std::unordered_map<uint64_t, bool> transparent_;
        std::unordered_map<uint64_t, bool> fullCube_;
    };

    void pushVertex(std::vector<ChunkVertex>& vertices, const glm::vec3& pos,
                    const glm::vec2& uv, uint32_t texIndex, uint32_t face = 0) {
        vertices.push_back(ChunkVertex::make(pos, uv, texIndex, face));
    }

    void pushIndices(std::vector<uint16_t>& indices, int baseVertex, bool flip) {
        if (flip) {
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

    // Greedy full-cube quad. UVs are tile-repeat units (sampler repeats).
    void appendGreedyQuad(
        SubChunk& subChunk,
        bool isTransparent,
        int dir,
        const glm::vec3& baseLocal,
        const glm::vec3& du,
        const glm::vec3& dv,
        int rectW,
        int rectH,
        uint16_t cellTex)
    {
        auto& vertices = isTransparent ? subChunk.transparentVertices : subChunk.vertices;
        auto& indices  = isTransparent ? subChunk.transparentIndices  : subChunk.indices;

        glm::vec3 corners[4] = { baseLocal, baseLocal + du, baseLocal + du + dv, baseLocal + dv };
        glm::vec2 uvs[4] = {
            {0.0f, static_cast<float>(rectH)},
            {static_cast<float>(rectW), static_cast<float>(rectH)},
            {static_cast<float>(rectW), 0.0f},
            {0.0f, 0.0f}
        };

        int baseVertex = static_cast<int>(vertices.size());
        for (int i = 0; i < 4; ++i) pushVertex(vertices, corners[i], uvs[i], cellTex, static_cast<uint32_t>(dir));
        pushIndices(indices, baseVertex, reverseWinding[dir]);
    }

    glm::vec2 normalizeUv(const glm::ivec2& px, const RawTextureData& tex) {
        float w = tex.width > 0 ? static_cast<float>(tex.width) : 16.0f;
        float h = tex.height > 0 ? static_cast<float>(tex.height) : 16.0f;
        return { static_cast<float>(px.x) / w, static_cast<float>(px.y) / h };
    }

    // Build 4 corner positions for an element quad in chunk-local space.
    // Corners follow the same (base, base+du, base+du+dv, base+dv) convention as
    // the greedy full-cube path so winding/culling matches the existing renderer.
    bool buildElementQuad(const Element& el, const Quad& q, const glm::vec3& blockLocal,
                          glm::vec3 outPos[4]) {
        glm::vec3 mn = glm::vec3(el.from) / 16.0f;
        glm::vec3 mx = glm::vec3(el.to) / 16.0f;
        glm::vec3 a = glm::min(mn, mx);
        glm::vec3 b = glm::max(mn, mx);

        switch (q.face) {
            case FaceDir::PosY: { // u=X, v=Z, plane y=b.y
                glm::vec3 base = blockLocal + glm::vec3(a.x, b.y, a.z);
                glm::vec3 du = glm::vec3(b.x - a.x, 0, 0);
                glm::vec3 dv = glm::vec3(0, 0, b.z - a.z);
                outPos[0]=base; outPos[1]=base+du; outPos[2]=base+du+dv; outPos[3]=base+dv;
                return true;
            }
            case FaceDir::NegY: { // u=X, v=Z, plane y=a.y
                glm::vec3 base = blockLocal + glm::vec3(a.x, a.y, a.z);
                glm::vec3 du = glm::vec3(b.x - a.x, 0, 0);
                glm::vec3 dv = glm::vec3(0, 0, b.z - a.z);
                outPos[0]=base; outPos[1]=base+du; outPos[2]=base+du+dv; outPos[3]=base+dv;
                return true;
            }
            case FaceDir::PosZ: { // u=X, v=Y, plane z=b.z
                glm::vec3 base = blockLocal + glm::vec3(a.x, a.y, b.z);
                glm::vec3 du = glm::vec3(b.x - a.x, 0, 0);
                glm::vec3 dv = glm::vec3(0, b.y - a.y, 0);
                outPos[0]=base; outPos[1]=base+du; outPos[2]=base+du+dv; outPos[3]=base+dv;
                return true;
            }
            case FaceDir::NegZ: { // u=X, v=Y, plane z=a.z
                glm::vec3 base = blockLocal + glm::vec3(a.x, a.y, a.z);
                glm::vec3 du = glm::vec3(b.x - a.x, 0, 0);
                glm::vec3 dv = glm::vec3(0, b.y - a.y, 0);
                outPos[0]=base; outPos[1]=base+du; outPos[2]=base+du+dv; outPos[3]=base+dv;
                return true;
            }
            case FaceDir::PosX: { // u=Z, v=Y, plane x=b.x
                glm::vec3 base = blockLocal + glm::vec3(b.x, a.y, a.z);
                glm::vec3 du = glm::vec3(0, 0, b.z - a.z);
                glm::vec3 dv = glm::vec3(0, b.y - a.y, 0);
                outPos[0]=base; outPos[1]=base+du; outPos[2]=base+du+dv; outPos[3]=base+dv;
                return true;
            }
            case FaceDir::NegX: { // u=Z, v=Y, plane x=a.x
                glm::vec3 base = blockLocal + glm::vec3(a.x, a.y, a.z);
                glm::vec3 du = glm::vec3(0, 0, b.z - a.z);
                glm::vec3 dv = glm::vec3(0, b.y - a.y, 0);
                outPos[0]=base; outPos[1]=base+du; outPos[2]=base+du+dv; outPos[3]=base+dv;
                return true;
            }
        }
        return false;
    }

    // Emit a single model quad (non-greedy). Winding is derived from geometry so
    // it works for arbitrary axis-aligned element faces.
    void appendElementQuad(
        SubChunk& subChunk,
        bool isTransparent,
        const glm::vec3& blockLocal,
        const Element& el,
        const Quad& q,
        const BlockModel& model,
        uint32_t textureBaseOffset)
    {
        glm::vec3 corners[4];
        if (!buildElementQuad(el, q, blockLocal, corners)) return;

        const auto& textures = model.getTextures();
        int texIdxLocal = q.tileIndex;
        RawTextureData dummy;
        dummy.width = 16; dummy.height = 16;
        const RawTextureData& tex = (texIdxLocal >= 0 && texIdxLocal < static_cast<int>(textures.size()))
            ? textures[texIdxLocal] : dummy;

        glm::vec2 uvMin = normalizeUv(q.uvFrom, tex);
        glm::vec2 uvMax = normalizeUv(q.uvTo, tex);
        // Map corners in the same order as buildElementQuad: (minU,minV),(maxU,minV),(maxU,maxV),(minU,maxV)
        glm::vec2 uvs[4] = {
            {uvMin.x, uvMin.y},
            {uvMax.x, uvMin.y},
            {uvMax.x, uvMax.y},
            {uvMin.x, uvMax.y}
        };

        auto& vertices = isTransparent ? subChunk.transparentVertices : subChunk.vertices;
        auto& indices  = isTransparent ? subChunk.transparentIndices  : subChunk.indices;

        uint32_t layer = textureBaseOffset + static_cast<uint32_t>(std::max(0, texIdxLocal));
        int baseVertex = static_cast<int>(vertices.size());
        for (int i = 0; i < 4; ++i) pushVertex(vertices, corners[i], uvs[i], layer, static_cast<uint32_t>(q.face));

        // Same winding convention as greedy full-cube faces.
        bool flip = false;
        switch (q.face) {
            case FaceDir::PosY: flip = false; break;
            case FaceDir::NegY: flip = true;  break;
            case FaceDir::PosZ: flip = true;  break;
            case FaceDir::NegZ: flip = false; break;
            case FaceDir::PosX: flip = false; break;
            case FaceDir::NegX: flip = true;  break;
        }
        pushIndices(indices, baseVertex, flip);
    }

    bool isFullCubeBlockId(const BlockInfoTable& info, uint64_t id) {
        return id != 0 && info.isFullCube(id);
    }

    void emitNonFullBlock(
        SubChunk& subChunk,
        const Block& block,
        int x, int yLocal, int z,
        const std::function<uint64_t(int,int,int)>& getBlock,
        const BlockInfoTable& info)
    {
        const auto& model = block.getModel();
        const glm::vec3 blockLocal(static_cast<float>(x), static_cast<float>(yLocal), static_cast<float>(z));
        bool transparent = block.isTransparent();
        uint32_t base = block.getTextureBaseOffset();
        for (const auto& el : model.getElements()) {
            for (const auto& q : el.quads) {
                // Skip faces that lie on the block boundary and are covered by a
                // neighboring full opaque cube. This avoids z-fighting/overlap
                // when a non-full block sits against a full block.
                bool coveredByFullNeighbor = false;
                if (!transparent) {
                    int nxv=0, nyv=0, nzv=0;
                    int boundary = 0;
                    switch (q.face) {
                        case FaceDir::PosX: nxv=1; boundary = el.to.x;   coveredByFullNeighbor = (boundary == 16); break;
                        case FaceDir::NegX: nxv=-1; boundary = el.from.x; coveredByFullNeighbor = (boundary == 0); break;
                        case FaceDir::PosY: nyv=1; boundary = el.to.y;   coveredByFullNeighbor = (boundary == 16); break;
                        case FaceDir::NegY: nyv=-1; boundary = el.from.y; coveredByFullNeighbor = (boundary == 0); break;
                        case FaceDir::PosZ: nzv=1; boundary = el.to.z;   coveredByFullNeighbor = (boundary == 16); break;
                        case FaceDir::NegZ: nzv=-1; boundary = el.from.z; coveredByFullNeighbor = (boundary == 0); break;
                    }
                    if (coveredByFullNeighbor) {
                        uint64_t neighbor = getBlock(x + nxv, yLocal + nyv, z + nzv);
                        if (isFullCubeBlockId(info, neighbor) && !info.isTransparent(neighbor)) {
                            continue;
                        }
                    }
                }

                appendElementQuad(subChunk, transparent, blockLocal, el, q, model, base);
            }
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

    BlockInfoTable info;
    info.build();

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

    // Pass 1: emit non-full-cube blocks directly (slabs, stairs, etc.).
    // No occlusion culling for these for now - emit all their model quads.
    for (int y = yBase; y < yEnd; ++y) {
        for (int z = 0; z < N; ++z) {
            for (int x = 0; x < N; ++x) {
                uint64_t blockId = getBlock(x, y, z);
                if (blockId == 0) continue;
                if (info.isFullCube(blockId)) continue;

                auto block = registry.getShared(blockId);
                if (!block) continue;
                emitNonFullBlock(subChunk, *block, x, y, z, getBlock, info);
            }
        }
    }

    // Pass 2: greedy mesh full-cube blocks.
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
                    if (!info.isFullCube(blockId)) continue; // non-full handled in pass 1

                    bool selfTrans = info.isTransparent(blockId);
                    uint64_t neighbor = getBlock(coords[0] + nx[dir], coords[1] + ny[dir], coords[2] + nz[dir]);
                    // Neighbor occlusion.
                    if (neighbor != 0 && info.isFullCube(neighbor)) {
                        if (selfTrans) {
                            continue;
                        } else {
                            if (!info.isTransparent(neighbor)) continue;
                        }
                    } else if (neighbor != 0 && !info.isFullCube(neighbor)) {
                        // Non-full neighbor: only cull if it fully covers this face (prevents z-fighting overlap).
                        auto neighborBlock = registry.getShared(neighbor);
                        if (!selfTrans && neighborBlock && !neighborBlock->isTransparent()) {
                            // opposite face of dir
                            FaceDir opp = faceDirs[dir];
                            switch (faceDirs[dir]) {
                                case FaceDir::PosX: opp = FaceDir::NegX; break;
                                case FaceDir::NegX: opp = FaceDir::PosX; break;
                                case FaceDir::PosY: opp = FaceDir::NegY; break;
                                case FaceDir::NegY: opp = FaceDir::PosY; break;
                                case FaceDir::PosZ: opp = FaceDir::NegZ; break;
                                case FaceDir::NegZ: opp = FaceDir::PosZ; break;
                            }
                            if (neighborBlock->getModel().coversFullFace(opp)) continue;
                        }
                        // otherwise emit (no occlusion culling for partial coverage)
                    } else {
                        // neighbor is air: emit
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

                    for (int dv2 = 0; dv2 < rectH; ++dv2) {
                        for (int du2 = 0; du2 < rectW; ++du2) {
                            visited[(v + dv2) * uDim + (u + du2)] = true;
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

                    glm::vec3 duVec = axisVec[ua] * static_cast<float>(rectW);
                    glm::vec3 dvVec = axisVec[va] * static_cast<float>(rectH);

                    appendGreedyQuad(subChunk, cellTrans, dir, baseLocal, duVec, dvVec, rectW, rectH, cellTex);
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

    BlockInfoTable info;
    info.build();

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

    // Emit non-full blocks on the border slice (only quads facing the gate).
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
            if (info.isFullCube(blockId)) continue;

            auto block = registry.getShared(blockId);
            if (!block) continue;
            // emit only quads on the gate face for this border pass
            const auto& model = block->getModel();
            glm::vec3 blockLocal(static_cast<float>(coords[0]), static_cast<float>(coords[1]), static_cast<float>(coords[2]));
            for (const auto& el : model.getElements()) {
                for (const auto& q : el.quads) {
                    if (q.face != faceDirs[gate]) continue;
                    bool coveredByFullNeighbor = false;
                    if (!block->isTransparent()) {
                        int boundary = 0;
                        switch (q.face) {
                            case FaceDir::PosX: boundary = el.to.x; coveredByFullNeighbor = (boundary == 16); break;
                            case FaceDir::NegX: boundary = el.from.x; coveredByFullNeighbor = (boundary == 0); break;
                            case FaceDir::PosY: boundary = el.to.y; coveredByFullNeighbor = (boundary == 16); break;
                            case FaceDir::NegY: boundary = el.from.y; coveredByFullNeighbor = (boundary == 0); break;
                            case FaceDir::PosZ: boundary = el.to.z; coveredByFullNeighbor = (boundary == 16); break;
                            case FaceDir::NegZ: boundary = el.from.z; coveredByFullNeighbor = (boundary == 0); break;
                        }
                        if (coveredByFullNeighbor) {
                            uint64_t neighbor = getBlock(coords[0] + nx[gate], coords[1] + ny[gate], coords[2] + nz[gate]);
                            if (isFullCubeBlockId(info, neighbor) && !info.isTransparent(neighbor)) continue;
                        }
                    }
                    appendElementQuad(subChunk, block->isTransparent(), blockLocal, el, q, model, block->getTextureBaseOffset());
                }
            }
        }
    }

    // Greedy full-cube faces for this gate.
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
            if (!info.isFullCube(blockId)) continue;

            bool selfTrans = info.isTransparent(blockId);
            uint64_t neighbor = getBlock(coords[0] + nx[gate], coords[1] + ny[gate], coords[2] + nz[gate]);
            if (neighbor != 0 && info.isFullCube(neighbor)) {
                if (selfTrans) {
                    continue;
                } else {
                    if (!info.isTransparent(neighbor)) continue;
                }
            }
            // if neighbor is air or non-full, emit (no occlusion culling for now)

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

            for (int dv2 = 0; dv2 < rectH; ++dv2) {
                for (int du2 = 0; du2 < rectW; ++du2) {
                    visited[(v + dv2) * uDim + (u + du2)] = true;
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

            glm::vec3 duVec = axisVec[ua] * static_cast<float>(rectW);
            glm::vec3 dvVec = axisVec[va] * static_cast<float>(rectH);

            appendGreedyQuad(subChunk, cellTrans, gate, baseLocal, duVec, dvVec, rectW, rectH, cellTex);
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