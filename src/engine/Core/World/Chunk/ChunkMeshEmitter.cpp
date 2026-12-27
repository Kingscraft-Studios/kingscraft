#include "engine/Core/World/Chunk/ChunkMeshEmitter.hpp"

#include "engine/Core/World/Chunk/ChunkOcclusion.hpp"

#include <algorithm>

namespace kc::engine {
namespace {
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

    glm::vec2 normalizeUv(const glm::ivec2& px, const RawTextureData& tex) {
        float w = tex.width > 0 ? static_cast<float>(tex.width) : 16.0f;
        float h = tex.height > 0 ? static_cast<float>(tex.height) : 16.0f;
        return { static_cast<float>(px.x) / w, static_cast<float>(px.y) / h };
    }
}

    void ChunkMeshEmitter::greedyQuad(SubChunk& subChunk, bool isTransparent, int dir,
                                      const glm::vec3& baseLocal, const glm::vec3& du, const glm::vec3& dv,
                                      int rectW, int rectH, uint16_t cellTex) {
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
        for (int i = 0; i < 4; ++i) pushVertex(vertices, corners[i], uvs[i], cellTex, static_cast<uint32_t>(kFaceDirs[dir]));
        pushIndices(indices, baseVertex, kReverseWinding[dir]);
    }

    void ChunkMeshEmitter::fullCubeFaceRect(SubChunk& subChunk, bool isTransparent, int dir,
                                            const glm::vec3& blockLocal, const FaceRect& r, uint16_t cellTex) {
        int na = kNormAxis[dir];
        int ns = kNormSign[dir];
        int ua = kUAxis[dir];
        int va = kVAxis[dir];

        int basePosArr[3] = {0, 0, 0};
        basePosArr[na] = (ns == 1 ? 1 : 0);

        glm::vec3 planeBase = blockLocal + glm::vec3((float)basePosArr[0], (float)basePosArr[1], (float)basePosArr[2]);
        glm::vec3 uOffset = kAxisVec[ua] * (static_cast<float>(r.u0) / 16.0f);
        glm::vec3 vOffset = kAxisVec[va] * (static_cast<float>(r.v0) / 16.0f);
        glm::vec3 base = planeBase + uOffset + vOffset;
        glm::vec3 du = kAxisVec[ua] * (static_cast<float>(r.u1 - r.u0) / 16.0f);
        glm::vec3 dv = kAxisVec[va] * (static_cast<float>(r.v1 - r.v0) / 16.0f);

        glm::vec2 uv0 = { static_cast<float>(r.u0) / 16.0f, static_cast<float>(r.v1) / 16.0f };
        glm::vec2 uv1 = { static_cast<float>(r.u1) / 16.0f, static_cast<float>(r.v1) / 16.0f };
        glm::vec2 uv2 = { static_cast<float>(r.u1) / 16.0f, static_cast<float>(r.v0) / 16.0f };
        glm::vec2 uv3 = { static_cast<float>(r.u0) / 16.0f, static_cast<float>(r.v0) / 16.0f };

        auto& vertices = isTransparent ? subChunk.transparentVertices : subChunk.vertices;
        auto& indices  = isTransparent ? subChunk.transparentIndices  : subChunk.indices;

        glm::vec3 corners[4] = { base, base + du, base + du + dv, base + dv };
        glm::vec2 uvs[4] = { uv0, uv1, uv2, uv3 };
        int baseVertex = static_cast<int>(vertices.size());
        for (int i = 0; i < 4; ++i) pushVertex(vertices, corners[i], uvs[i], cellTex, static_cast<uint32_t>(kFaceDirs[dir]));
        pushIndices(indices, baseVertex, kReverseWinding[dir]);
    }

    void ChunkMeshEmitter::elementQuadClipped(SubChunk& subChunk, bool isTransparent,
                                              const glm::vec3& blockLocal, const Element& el, const Quad& q,
                                              const BlockModel& model, uint32_t textureBaseOffset,
                                              const std::vector<FaceRect>& occluders,
                                              std::vector<FaceRect>& visibleScratch,
                                              std::vector<FaceRect>& subtractScratch) {
        FaceRect full = elementFaceRect(el, q.face);
        if (!full.valid()) return;
        visibleScratch.clear();
        if (occluders.empty()) visibleScratch.push_back(full);
        else subtractRects(full, occluders, visibleScratch, subtractScratch);
        if (visibleScratch.empty()) return;

        const auto& textures = model.getTextures();
        int texIdxLocal = q.tileIndex;
        RawTextureData dummy; dummy.width = 16; dummy.height = 16;
        const RawTextureData& tex = (texIdxLocal >= 0 && texIdxLocal < static_cast<int>(textures.size()))
            ? textures[texIdxLocal] : dummy;

        glm::vec2 uvMin = normalizeUv(q.uvFrom, tex);
        glm::vec2 uvMax = normalizeUv(q.uvTo, tex);

        glm::ivec3 a = glm::min(el.from, el.to);
        glm::ivec3 b = glm::max(el.from, el.to);
        glm::ivec3 base16{}, duAxis{}, dvAxis{};
        getFaceAxes(q.face, base16, duAxis, dvAxis, a, b);

        const float fullU = static_cast<float>(std::max(1, full.u1 - full.u0));
        const float fullV = static_cast<float>(std::max(1, full.v1 - full.v0));

        for (const auto& r : visibleScratch) {
            float t0u = (static_cast<float>(r.u0 - full.u0)) / fullU;
            float t1u = (static_cast<float>(r.u1 - full.u0)) / fullU;
            float t0v = (static_cast<float>(r.v0 - full.v0)) / fullV;
            float t1v = (static_cast<float>(r.v1 - full.v0)) / fullV;

            int ou0 = r.u0 - full.u0;
            int ou1 = r.u1 - full.u0;
            int ov0 = r.v0 - full.v0;
            int ov1 = r.v1 - full.v0;
            glm::ivec3 c0 = base16 + duAxis * ou0 + dvAxis * ov0;
            glm::ivec3 c1 = base16 + duAxis * ou1 + dvAxis * ov0;
            glm::ivec3 c2 = base16 + duAxis * ou1 + dvAxis * ov1;
            glm::ivec3 c3 = base16 + duAxis * ou0 + dvAxis * ov1;

            glm::vec3 corners[4] = { toLocal(c0, blockLocal), toLocal(c1, blockLocal), toLocal(c2, blockLocal), toLocal(c3, blockLocal) };
            glm::vec2 uvs[4] = {
                { glm::mix(uvMin.x, uvMax.x, t0u), glm::mix(uvMin.y, uvMax.y, t0v) },
                { glm::mix(uvMin.x, uvMax.x, t1u), glm::mix(uvMin.y, uvMax.y, t0v) },
                { glm::mix(uvMin.x, uvMax.x, t1u), glm::mix(uvMin.y, uvMax.y, t1v) },
                { glm::mix(uvMin.x, uvMax.x, t0u), glm::mix(uvMin.y, uvMax.y, t1v) }
            };

            auto& vertices = isTransparent ? subChunk.transparentVertices : subChunk.vertices;
            auto& indices  = isTransparent ? subChunk.transparentIndices  : subChunk.indices;
            uint32_t layer = textureBaseOffset + static_cast<uint32_t>(std::max(0, texIdxLocal));
            int baseVertex = static_cast<int>(vertices.size());
            for (int i = 0; i < 4; ++i) pushVertex(vertices, corners[i], uvs[i], layer, static_cast<uint32_t>(q.face));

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
    }

} // namespace kc::engine
