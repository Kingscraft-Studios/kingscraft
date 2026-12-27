#pragma once

#include "engine/Core/World/Chunk/ChunkMeshContext.hpp"

namespace kc::engine {

    class ChunkMeshEmitter {
    public:
        static void greedyQuad(SubChunk& subChunk, bool isTransparent, int dir,
                               const glm::vec3& baseLocal, const glm::vec3& du, const glm::vec3& dv,
                               int rectW, int rectH, uint16_t cellTex);

        static void fullCubeFaceRect(SubChunk& subChunk, bool isTransparent, int dir,
                                     const glm::vec3& blockLocal, const FaceRect& r, uint16_t cellTex);

        static void elementQuadClipped(SubChunk& subChunk, bool isTransparent,
                                       const glm::vec3& blockLocal, const Element& el, const Quad& q,
                                       const BlockModel& model, uint32_t textureBaseOffset,
                                       const std::vector<FaceRect>& occluders,
                                       std::vector<FaceRect>& visibleScratch,
                                       std::vector<FaceRect>& subtractScratch);
    };

} // namespace kc::engine
