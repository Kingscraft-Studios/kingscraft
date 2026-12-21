#pragma once

#include "engine/Core/World/Chunk/ChunkMeshContext.hpp"

namespace kc::engine {

    FaceRect intersectRect(const FaceRect& a, const FaceRect& b);
    std::vector<FaceRect> subtractRects(const FaceRect& src, const std::vector<FaceRect>& occluders);

    FaceRect elementFaceRect(const Element& el, FaceDir dir);
    bool elementHasFace(const Element& el, FaceDir dir);

    std::vector<FaceRect> collectNeighborOccluders(const MeshContext& ctx, const Block* neighbor, FaceDir incomingDir);
    std::vector<FaceRect> collectSameBlockOccluders(const Element& el, const Quad& q, const BlockModel& model);

    void getFaceAxes(FaceDir dir, glm::ivec3& base, glm::ivec3& duAxis, glm::ivec3& dvAxis,
                     const glm::ivec3& a, const glm::ivec3& b);
    glm::vec3 toLocal(const glm::ivec3& p16, const glm::vec3& blockLocal);

} // namespace kc::engine
