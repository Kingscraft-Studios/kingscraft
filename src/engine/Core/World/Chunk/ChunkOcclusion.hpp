#pragma once

#include "engine/Core/World/Chunk/ChunkMeshContext.hpp"

namespace kc::engine {

    FaceRect intersectRect(const FaceRect& a, const FaceRect& b);
    void subtractRects(const FaceRect& src, const std::vector<FaceRect>& occluders,
                       std::vector<FaceRect>& result, std::vector<FaceRect>& scratch);

    FaceRect elementFaceRect(const Element& el, FaceDir dir);
    bool elementHasFace(const Element& el, FaceDir dir);

    void collectNeighborOccluders(const MeshBlockCell& neighbor, FaceDir incomingDir,
                                  std::vector<FaceRect>& out);
    void collectSameBlockOccluders(const Element& el, const Quad& q, const BlockModel& model,
                                   std::vector<FaceRect>& occluders);

    void getFaceAxes(FaceDir dir, glm::ivec3& base, glm::ivec3& duAxis, glm::ivec3& dvAxis,
                     const glm::ivec3& a, const glm::ivec3& b);
    glm::vec3 toLocal(const glm::ivec3& p16, const glm::vec3& blockLocal);

} // namespace kc::engine
