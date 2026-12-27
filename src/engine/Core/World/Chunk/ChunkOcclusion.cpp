#include "engine/Core/World/Chunk/ChunkOcclusion.hpp"

#include <algorithm>

namespace kc::engine {

    FaceRect intersectRect(const FaceRect& a, const FaceRect& b) {
        FaceRect r{ std::max(a.u0, b.u0), std::max(a.v0, b.v0), std::min(a.u1, b.u1), std::min(a.v1, b.v1) };
        return r.valid() ? r : FaceRect{};
    }

    static void subtractOneRect(const FaceRect& src, const FaceRect& occ, std::vector<FaceRect>& out) {
        FaceRect i = intersectRect(src, occ);
        if (!i.valid()) { out.push_back(src); return; }
        // Split src into disjoint rects around the intersection. Keep the
        // side strips full-height, then limit the top/bottom strips to the
        // intersection's horizontal span so the four corners are not emitted
        // twice (which would create coplanar overlapping faces).
        if (src.u0 < i.u0) out.push_back({src.u0, src.v0, i.u0, src.v1});
        if (i.u1 < src.u1) out.push_back({i.u1, src.v0, src.u1, src.v1});
        if (src.v0 < i.v0) out.push_back({i.u0, src.v0, i.u1, i.v0});
        if (i.v1 < src.v1) out.push_back({i.u0, i.v1, i.u1, src.v1});
    }

    void subtractRects(const FaceRect& src, const std::vector<FaceRect>& occluders,
                       std::vector<FaceRect>& result, std::vector<FaceRect>& scratch) {
        result.clear();
        scratch.clear();
        if (src.valid()) result.push_back(src);
        for (const auto& occ : occluders) {
            if (result.empty()) break;
            scratch.clear();
            for (const auto& r : result) subtractOneRect(r, occ, scratch);
            result.swap(scratch);
        }
    }

    FaceRect elementFaceRect(const Element& el, FaceDir dir) {
        glm::ivec3 a = glm::min(el.from, el.to);
        glm::ivec3 b = glm::max(el.from, el.to);
        switch (dir) {
            case FaceDir::PosY:
            case FaceDir::NegY: return {a.x, a.z, b.x, b.z};
            case FaceDir::PosZ:
            case FaceDir::NegZ: return {a.x, a.y, b.x, b.y};
            case FaceDir::PosX:
            case FaceDir::NegX: return {a.z, a.y, b.z, b.y};
        }
        return {};
    }

    bool elementHasFace(const Element& el, FaceDir dir) {
        for (const auto& q : el.quads) if (q.face == dir) return true;
        return false;
    }

    void collectNeighborOccluders(const MeshBlockCell& neighbor, FaceDir incomingDir,
                                  std::vector<FaceRect>& out) {
        out.clear();
        const Block* block = neighbor.block();
        if (!block) return;
        if (neighbor.isFullCube()) {
            if (!neighbor.isTransparent()) out.push_back({0, 0, 16, 16});
            return;
        }
        if (neighbor.isTransparent()) return;

        // Opposite face on the neighbor that touches us.
        FaceDir opp = incomingDir;
        switch (incomingDir) {
            case FaceDir::PosX: opp = FaceDir::NegX; break;
            case FaceDir::NegX: opp = FaceDir::PosX; break;
            case FaceDir::PosY: opp = FaceDir::NegY; break;
            case FaceDir::NegY: opp = FaceDir::PosY; break;
            case FaceDir::PosZ: opp = FaceDir::NegZ; break;
            case FaceDir::NegZ: opp = FaceDir::PosZ; break;
        }

        for (const auto& el : block->getModel().getElements()) {
            bool onBoundary = false;
            switch (opp) {
                case FaceDir::PosX: onBoundary = (el.to.x == 16); break;
                case FaceDir::NegX: onBoundary = (el.from.x == 0); break;
                case FaceDir::PosY: onBoundary = (el.to.y == 16); break;
                case FaceDir::NegY: onBoundary = (el.from.y == 0); break;
                case FaceDir::PosZ: onBoundary = (el.to.z == 16); break;
                case FaceDir::NegZ: onBoundary = (el.from.z == 0); break;
            }
            if (!onBoundary) continue;
            if (!elementHasFace(el, opp)) continue;
            out.push_back(elementFaceRect(el, opp));
        }
    }

    void collectSameBlockOccluders(const Element& el, const Quad& q, const BlockModel& model,
                                   std::vector<FaceRect>& occluders) {
        occluders.clear();
        const glm::ivec3 a = glm::min(el.from, el.to);
        const glm::ivec3 b = glm::max(el.from, el.to);
        for (const auto& other : model.getElements()) {
            if (&other == &el) continue;
            glm::ivec3 oa = glm::min(other.from, other.to);
            glm::ivec3 ob = glm::max(other.from, other.to);
            bool touches = false;
            FaceDir opp = q.face;
            switch (q.face) {
                case FaceDir::PosX: opp = FaceDir::NegX; touches = (oa.x == b.x); break;
                case FaceDir::NegX: opp = FaceDir::PosX; touches = (ob.x == a.x); break;
                case FaceDir::PosY: opp = FaceDir::NegY; touches = (oa.y == b.y); break;
                case FaceDir::NegY: opp = FaceDir::PosY; touches = (ob.y == a.y); break;
                case FaceDir::PosZ: opp = FaceDir::NegZ; touches = (oa.z == b.z); break;
                case FaceDir::NegZ: opp = FaceDir::PosZ; touches = (ob.z == a.z); break;
            }
            if (touches && elementHasFace(other, opp)) {
                occluders.push_back(elementFaceRect(other, opp));
            }
        }
    }

    void getFaceAxes(FaceDir dir, glm::ivec3& base, glm::ivec3& duAxis, glm::ivec3& dvAxis,
                     const glm::ivec3& a, const glm::ivec3& b) {
        switch (dir) {
            case FaceDir::PosY: base = {a.x, b.y, a.z}; duAxis = {1, 0, 0}; dvAxis = {0, 0, 1}; break;
            case FaceDir::NegY: base = {a.x, a.y, a.z}; duAxis = {1, 0, 0}; dvAxis = {0, 0, 1}; break;
            case FaceDir::PosZ: base = {a.x, a.y, b.z}; duAxis = {1, 0, 0}; dvAxis = {0, 1, 0}; break;
            case FaceDir::NegZ: base = {a.x, a.y, a.z}; duAxis = {1, 0, 0}; dvAxis = {0, 1, 0}; break;
            case FaceDir::PosX: base = {b.x, a.y, a.z}; duAxis = {0, 0, 1}; dvAxis = {0, 1, 0}; break;
            case FaceDir::NegX: base = {a.x, a.y, a.z}; duAxis = {0, 0, 1}; dvAxis = {0, 1, 0}; break;
        }
    }

    glm::vec3 toLocal(const glm::ivec3& p16, const glm::vec3& blockLocal) {
        return blockLocal + glm::vec3(p16) / 16.0f;
    }

} // namespace kc::engine
