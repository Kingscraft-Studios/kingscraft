#include "engine/Renderer/UI/Engine/UiBlockIconRenderer.hpp"
#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/Resources/TextureDecoder.hpp"
#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace kc::engine {

    namespace {
        glm::vec4 sampleNearest(const DecodedTextureData& img, float u, float v) {
            if (!img.isValid() || img.width <= 0 || img.height <= 0) return glm::vec4(0.0f);
            // UVs in [0,1], v=0 top.
            u = std::clamp(u, 0.0f, 1.0f);
            v = std::clamp(v, 0.0f, 1.0f);
            int x = std::clamp(static_cast<int>(u * img.width), 0, img.width - 1);
            int y = std::clamp(static_cast<int>(v * img.height), 0, img.height - 1);
            const size_t idx = (static_cast<size_t>(y) * img.width + x) * 4;
            return glm::vec4(img.pixels[idx] / 255.0f, img.pixels[idx + 1] / 255.0f,
                             img.pixels[idx + 2] / 255.0f, img.pixels[idx + 3] / 255.0f);
        }

        float faceShade(FaceDir face) {
            // Minecraft-like inventory lighting: top bright, front medium, side darker.
            switch (face) {
                case FaceDir::PosY: return 1.00f;
                case FaceDir::PosX: return 0.80f;
                case FaceDir::PosZ: return 0.86f;
                case FaceDir::NegX:
                case FaceDir::NegZ: return 0.72f;
                case FaceDir::NegY: return 0.55f;
            }
            return 1.0f;
        }

        glm::vec3 transformIsoVector(const glm::vec3& v) {
            // Standard Minecraft inventory pose: yaw 45 degrees, tilt 30 degrees.
            const float cosY = 0.70710678f;
            const float sinY = 0.70710678f;
            const float cosX = 0.86602540f;
            const float sinX = 0.5f;
            const float rx = v.x * cosY - v.z * sinY;
            const float yawDepth = v.x * sinY + v.z * cosY;
            return {rx, v.y * cosX - yawDepth * sinX,
                    v.y * sinX + yawDepth * cosX};
        }

        glm::vec3 transformIso(const glm::vec3& p) {
            return transformIsoVector(p - glm::vec3(0.5f));
        }

        glm::vec3 faceNormal(FaceDir face) {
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

        bool faceFacesCamera(FaceDir face) {
            // Positive transformed Z is closer to this orthographic camera.
            return transformIsoVector(faceNormal(face)).z > 0.0001f;
        }

        bool buildFaceQuad(FaceDir face, const glm::vec3& mn, const glm::vec3& mx,
                           std::array<glm::vec3, 4>& points,
                           std::array<glm::vec2, 4>& uvCorners) {
            switch (face) {
                case FaceDir::PosY:
                    points = {glm::vec3(mn.x,mx.y,mn.z), glm::vec3(mx.x,mx.y,mn.z),
                              glm::vec3(mx.x,mx.y,mx.z), glm::vec3(mn.x,mx.y,mx.z)};
                    uvCorners = {glm::vec2(0,0), {1,0}, {1,1}, {0,1}};
                    return true;
                case FaceDir::NegY:
                    points = {glm::vec3(mn.x,mn.y,mx.z), glm::vec3(mx.x,mn.y,mx.z),
                              glm::vec3(mx.x,mn.y,mn.z), glm::vec3(mn.x,mn.y,mn.z)};
                    uvCorners = {glm::vec2(0,0), {1,0}, {1,1}, {0,1}};
                    return true;
                case FaceDir::PosX:
                    points = {glm::vec3(mx.x,mx.y,mn.z), glm::vec3(mx.x,mx.y,mx.z),
                              glm::vec3(mx.x,mn.y,mx.z), glm::vec3(mx.x,mn.y,mn.z)};
                    uvCorners = {glm::vec2(0,0), {1,0}, {1,1}, {0,1}};
                    return true;
                case FaceDir::NegX:
                    points = {glm::vec3(mn.x,mx.y,mx.z), glm::vec3(mn.x,mx.y,mn.z),
                              glm::vec3(mn.x,mn.y,mn.z), glm::vec3(mn.x,mn.y,mx.z)};
                    uvCorners = {glm::vec2(0,0), {1,0}, {1,1}, {0,1}};
                    return true;
                case FaceDir::PosZ:
                    points = {glm::vec3(mn.x,mx.y,mx.z), glm::vec3(mx.x,mx.y,mx.z),
                              glm::vec3(mx.x,mn.y,mx.z), glm::vec3(mn.x,mn.y,mx.z)};
                    uvCorners = {glm::vec2(0,0), {1,0}, {1,1}, {0,1}};
                    return true;
                case FaceDir::NegZ:
                    points = {glm::vec3(mx.x,mx.y,mn.z), glm::vec3(mn.x,mx.y,mn.z),
                              glm::vec3(mn.x,mn.y,mn.z), glm::vec3(mx.x,mn.y,mn.z)};
                    uvCorners = {glm::vec2(0,0), {1,0}, {1,1}, {0,1}};
                    return true;
            }
            return false;
        }

        // Rasterize a textured quad into RGBA buffer with depth.
        void rasterQuad(std::vector<unsigned char>& out, std::vector<float>& depth,
                        int size, const std::array<glm::vec3,4>& pts,
                        const std::array<glm::vec2,4>& uvs,
                        const DecodedTextureData& tex, float shade) {
            // Project
            std::array<glm::vec2,4> p2;
            std::array<float,4> viewDepth;
            for (int i = 0; i < 4; ++i) {
                const glm::vec3 view = transformIso(pts[i]);
                p2[i] = {size * 0.5f + view.x * size * 0.52f,
                         size * 0.56f - view.y * size * 0.52f};
                viewDepth[i] = view.z;
            }

            // Bounding box
            int minX = size, maxX = -1, minY = size, maxY = -1;
            for (int i = 0; i < 4; ++i) {
                minX = std::min(minX, static_cast<int>(std::floor(p2[i].x)));
                maxX = std::max(maxX, static_cast<int>(std::ceil(p2[i].x)));
                minY = std::min(minY, static_cast<int>(std::floor(p2[i].y)));
                maxY = std::max(maxY, static_cast<int>(std::ceil(p2[i].y)));
            }
            minX = std::clamp(minX, 0, size - 1);
            maxX = std::clamp(maxX, 0, size - 1);
            minY = std::clamp(minY, 0, size - 1);
            maxY = std::clamp(maxY, 0, size - 1);

            auto edge = [](const glm::vec2& a, const glm::vec2& b, const glm::vec2& c) {
                return (c.x - a.x) * (b.y - a.y) - (c.y - a.y) * (b.x - a.x);
            };

            // Split quad into two triangles (0,1,2) and (0,2,3)
            const int idx[2][3] = {{0,1,2},{0,2,3}};
            for (int t = 0; t < 2; ++t) {
                int i0 = idx[t][0], i1 = idx[t][1], i2 = idx[t][2];
                glm::vec2 a = p2[i0], b = p2[i1], c = p2[i2];
                float area = edge(a,b,c);
                if (std::abs(area) < 0.0001f) continue;
                for (int py = minY; py <= maxY; ++py) {
                    for (int px = minX; px <= maxX; ++px) {
                        glm::vec2 p(px + 0.5f, py + 0.5f);
                        float w0 = edge(b,c,p);
                        float w1 = edge(c,a,p);
                        float w2 = edge(a,b,p);
                        if ((w0 < 0 || w1 < 0 || w2 < 0) && (w0 > 0 || w1 > 0 || w2 > 0)) continue;
                        w0 /= area; w1 /= area; w2 /= area;
                        float z = w0 * viewDepth[i0] + w1 * viewDepth[i1] + w2 * viewDepth[i2];
                        const size_t di = static_cast<size_t>(py) * size + px;
                        if (z < depth[di]) continue;
                        glm::vec2 uv = uvs[i0] * w0 + uvs[i1] * w1 + uvs[i2] * w2;
                        glm::vec4 col = sampleNearest(tex, uv.x, uv.y);
                        if (col.a < 0.01f) continue;
                        depth[di] = z;
                        const size_t oi = di * 4;
                        out[oi + 0] = static_cast<unsigned char>(std::clamp(col.r * shade, 0.0f, 1.0f) * 255.0f);
                        out[oi + 1] = static_cast<unsigned char>(std::clamp(col.g * shade, 0.0f, 1.0f) * 255.0f);
                        out[oi + 2] = static_cast<unsigned char>(std::clamp(col.b * shade, 0.0f, 1.0f) * 255.0f);
                        out[oi + 3] = static_cast<unsigned char>(std::clamp(col.a, 0.0f, 1.0f) * 255.0f);
                    }
                }
            }
        }

        std::vector<unsigned char> renderBlockIconRgba(const Block& block, int size) {
            std::vector<unsigned char> out(static_cast<size_t>(size) * size * 4, 0);
            std::vector<float> depth(static_cast<size_t>(size) * size, -100000.0f);

            const BlockModel& model = block.getModel();
            const auto& textures = model.getTextures();
            if (textures.empty()) return out;

            // Decode textures once per icon build (cache miss only).
            std::vector<DecodedTextureData> decoded;
            decoded.reserve(textures.size());
            for (const auto& tex : textures) decoded.push_back(TextureDecoder::decodeTextureData(tex));

            for (const auto& el : model.getElements()) {
                glm::vec3 from = glm::vec3(el.from) / 16.0f;
                glm::vec3 to = glm::vec3(el.to) / 16.0f;
                // Ensure min/max
                glm::vec3 mn = glm::min(from, to);
                glm::vec3 mx = glm::max(from, to);

                for (const Quad& quad : el.quads) {
                    const FaceDir face = quad.face;
                    if (!faceFacesCamera(face)) continue;

                    int texIndex = quad.tileIndex;
                    if (texIndex < 0 || texIndex >= static_cast<int>(decoded.size())) continue;
                    if (!decoded[texIndex].isValid() ||
                        decoded[texIndex].width <= 0 || decoded[texIndex].height <= 0) continue;

                    std::array<glm::vec3,4> pts;
                    std::array<glm::vec2,4> uvs;
                    std::array<glm::vec2,4> uvCorners;
                    if (!buildFaceQuad(face, mn, mx, pts, uvCorners)) continue;
                    const glm::vec2 uvFrom = glm::vec2(quad.uvFrom) /
                        glm::vec2(decoded[texIndex].width, decoded[texIndex].height);
                    const glm::vec2 uvTo = glm::vec2(quad.uvTo) /
                        glm::vec2(decoded[texIndex].width, decoded[texIndex].height);
                    for (size_t i = 0; i < uvs.size(); ++i) {
                        uvs[i] = glm::mix(uvFrom, uvTo, uvCorners[i]);
                    }

                    const float shade = faceShade(face);
                    rasterQuad(out, depth, size, pts, uvs, decoded[texIndex], shade);
                }
            }
            return out;
        }
    }

    std::vector<unsigned char> UiBlockIconRenderer::render(const Block& block, int size) {
        return renderBlockIconRgba(block, size);
    }

} // namespace kc::engine