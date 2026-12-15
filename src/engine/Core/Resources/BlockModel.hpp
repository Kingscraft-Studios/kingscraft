#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace kc::engine {

    struct DecodedTextureData {
        std::vector<unsigned char> pixels;
        int width = 0;
        int height = 0;

        bool isValid() const { return !pixels.empty(); }
    };

struct RawTextureData {
    std::vector<unsigned char> rawData;
    int width = 0;
    int height = 0;

    // Where this slot was loaded from. Diagnostics only; it lets the atlas
    // builder name the file behind a failed layer instead of a layer index.
    std::string sourcePath;

    bool isValid() const { return !rawData.empty(); }
};

enum class FaceDir : uint8_t { PosX, NegX, PosY, NegY, PosZ, NegZ };

struct Quad {
    FaceDir face;
    glm::ivec2 uvFrom;
    glm::ivec2 uvTo;
    int tileIndex = 0;
};

struct Element {
    glm::ivec3 from;
    glm::ivec3 to;
    std::vector<Quad> quads;
};

class BlockModel {
    std::vector<Element> elements_;
    std::vector<RawTextureData> textures_;
public:
    BlockModel() = default;
    BlockModel(std::vector<Element> elements, std::vector<RawTextureData> textures)
        : elements_(std::move(elements)), textures_(std::move(textures)) {}

    const auto& getElements() const { return elements_; }
    const auto& getTextures() const { return textures_; }

    const Quad* findQuad(FaceDir dir) const {
        for (const auto& el : elements_)
            for (const auto& q : el.quads)
                if (q.face == dir) return &q;
        return nullptr;
    }

    // True only for a single element that fully covers the 0..16 block volume and
    // exposes all 6 faces. These can use the fast greedy full-cube mesher path.
    bool isFullCube() const {
        if (elements_.size() != 1) return false;
        const auto& el = elements_[0];
        if (el.from != glm::ivec3(0) || el.to != glm::ivec3(16)) return false;
        bool has[6] = {false, false, false, false, false, false};
        for (const auto& q : el.quads) {
            int i = static_cast<int>(q.face);
            if (i >= 0 && i < 6) has[i] = true;
        }
        for (bool h : has) if (!h) return false;
        return true;
    }

    // Returns true if any element has a quad on `dir` that lies on the block
    // boundary and fully covers that face (0..16 on both axes). Used to avoid
    // z-fighting between a full cube and a non-full neighbor.
    bool coversFullFace(FaceDir dir) const {
        for (const auto& el : elements_) {
            bool onBoundary = false;
            switch (dir) {
                case FaceDir::PosX: onBoundary = (el.to.x == 16); break;
                case FaceDir::NegX: onBoundary = (el.from.x == 0); break;
                case FaceDir::PosY: onBoundary = (el.to.y == 16); break;
                case FaceDir::NegY: onBoundary = (el.from.y == 0); break;
                case FaceDir::PosZ: onBoundary = (el.to.z == 16); break;
                case FaceDir::NegZ: onBoundary = (el.from.z == 0); break;
            }
            if (!onBoundary) continue;
            bool hasFace = false;
            for (const auto& q : el.quads) if (q.face == dir) { hasFace = true; break; }
            if (!hasFace) continue;

            int u0=0,u1=0,v0=0,v1=0;
            switch (dir) {
                case FaceDir::PosX: case FaceDir::NegX:
                    u0 = el.from.z; u1 = el.to.z; v0 = el.from.y; v1 = el.to.y; break;
                case FaceDir::PosY: case FaceDir::NegY:
                    u0 = el.from.x; u1 = el.to.x; v0 = el.from.z; v1 = el.to.z; break;
                case FaceDir::PosZ: case FaceDir::NegZ:
                    u0 = el.from.x; u1 = el.to.x; v0 = el.from.y; v1 = el.to.y; break;
            }
            if (u0 <= 0 && u1 >= 16 && v0 <= 0 && v1 >= 16) return true;
        }
        return false;
    }

    int addTexture(RawTextureData tex) {
        int idx = static_cast<int>(textures_.size());
        textures_.push_back(std::move(tex));
        return idx;
    }
};

} // namespace kc::engine
