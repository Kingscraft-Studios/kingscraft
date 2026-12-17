#include "engine/Renderer/UI/Overlay/UiHotbarOverlay.hpp"
#include "engine/Util/StringUtils.hpp"
#include "engine/Renderer/UI/UiWrapper.hpp"
#include "engine/Renderer/UI/Engine/UiStyle.hpp"
#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Items/BlockItem.hpp"
#include "engine/Core/Items/Items.hpp"
#include "engine/Core/Config/Constants.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/Resources/TextureDecoder.hpp"
#include "engine/Renderer/UI/Engine/UiRenderer.hpp"
#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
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

        UiStyle emptySlotStyle() {
            return UiStyle{
                .mode = RenderMode::Solid,
                .color1 = {0.0f, 0.0f, 0.0f, 0.0f},
            };
        }
    }

    void UiHotbarOverlay::init(UiWrapper& ui, float screenW, float screenH) {
        bgStyle_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Solid,
            .color1 = {0.1f, 0.1f, 0.1f, 0.8f},
        });
        slotStyle_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Solid,
            .color1 = {0.5f, 0.5f, 0.5f, 0.5f},
        });
        selectionStyle_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Solid,
            .color1 = {1.0f, 1.0f, 1.0f, 0.8f},
        });
        countStyle_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Font,
            .color1 = {1.0f, 1.0f, 1.0f, 1.0f},
        });

        // The default hotbar holds items. Block items resolve their icon from
        // the block's model/texture layer; empty slots stay solid.
        assignDefaultItems();
        iconsDirty_ = true;

        // Initialize with empty styles, then resolve once (item-change/init only).
        for (int i = 0; i < SLOT_COUNT; ++i) {
            iconStyles_[i] = ui.createStyle(emptySlotStyle());
        }
        ensureIconsResolved(ui);

        bg_.setStyleIndex(bgStyle_.index());
        bg_.setName("HotbarBg");
        group_.add(&bg_);

        selection_.setStyleIndex(selectionStyle_.index());
        selection_.setName("HotbarSel");
        group_.add(&selection_);

        for (int i = 0; i < SLOT_COUNT; ++i) {
            slots_[i].setStyleIndex(slotStyle_.index());
            slots_[i].setName(StringUtils::build("HotbarSlot_{}", i));
            group_.add(&slots_[i]);

            slotIcons_[i].setStyleIndex(iconStyles_[i].index());
            slotIcons_[i].setName(StringUtils::build("HotbarIcon_{}", i));
            group_.add(&slotIcons_[i]);

            countTexts_[i].setStyleIndex(countStyle_.index());
            countTexts_[i].setFont("default");
            countTexts_[i].setFontSize(14.0f);
            countTexts_[i].setTextCentered(true);
            countTexts_[i].setName(StringUtils::build("HotbarCount_{}", i));
            group_.add(&countTexts_[i]);
        }

        refreshCountTexts(ui);
        layoutElements(screenW, screenH);
        group_.addToWrapper(ui);
    }


    void UiHotbarOverlay::assignDefaultItems() {
        const auto fullStack = [](const Item& item) {
            return ItemStack(item, item.getMaxStackSize());
        };
        slotStacks_[0] = fullStack(*Items::GRASS_BLOCK);
        slotStacks_[1] = fullStack(*Items::DIRT);
        slotStacks_[2] = fullStack(*Items::STONE);
        slotStacks_[3] = fullStack(*Items::SAND);
        slotStacks_[4] = fullStack(*Items::SANDSTONE);
        slotStacks_[5] = fullStack(*Items::GRAVEL);
        // Water has no item (unobtainable); slots 6-8 start empty.
        slotStacks_[6].reset();
        slotStacks_[7].reset();
        slotStacks_[8].reset();
        iconsDirty_ = true;
    }

    const ItemStack* UiHotbarOverlay::getSlotStack(int slot) const {
        if (slot < 0 || slot >= SLOT_COUNT) return nullptr;
        return slotStacks_[slot] ? &*slotStacks_[slot] : nullptr;
    }

    bool UiHotbarOverlay::canAcceptItem(const Item& item) const {
        const int max = item.getMaxStackSize();
        for (const auto& stack : slotStacks_) {
            if (!stack) return true;
            if (&stack->getItem() == &item && stack->getCount() < max) return true;
        }
        return false;
    }

    void UiHotbarOverlay::addItem(UiWrapper& ui, const Item& item, int count) {
        if (count <= 0) return;
        UiGuard guard(ui);
        const int max = item.getMaxStackSize();

        for (auto& stack : slotStacks_) {
            if (!stack || &stack->getItem() != &item || stack->getCount() >= max) continue;
            const int added = std::min(max - stack->getCount(), count);
            stack->setCount(stack->getCount() + added);
            count -= added;
            if (count == 0) break;
        }
        for (auto& stack : slotStacks_) {
            // The first loop may have already placed everything. Never emplace
            // with count 0: ItemStack normalizes that to 1, duplicating the item.
            if (count <= 0) break;
            if (stack) continue;
            const int added = std::min(max, count);
            stack.emplace(item, added);
            count -= added;
            if (count == 0) break;
        }

        refreshCountTexts(ui);
        iconsDirty_ = true;
        ensureIconsResolved(ui);
    }

    bool UiHotbarOverlay::consumeSelected(UiWrapper& ui, int count) {
        if (count <= 0) return true;
        const int index = selectedSlot_.load(std::memory_order_acquire);
        if (index < 0 || index >= SLOT_COUNT) return false;

        UiGuard guard(ui);
        auto& stack = slotStacks_[index];
        if (!stack || stack->getCount() < count) return false;

        const int remaining = stack->getCount() - count;
        if (remaining <= 0) stack.reset();
        else stack->setCount(remaining);

        refreshCountTexts(ui);
        iconsDirty_ = true;
        ensureIconsResolved(ui);
        return true;
    }

    void UiHotbarOverlay::cleanup(UiWrapper& ui) {
        group_.removeFromWrapper(ui);
        UiGuard guard(ui);
        for (int i = 0; i < SLOT_COUNT; ++i) {
            countTexts_[i].setText("");
            countCache_[i] = 0;
        }
        for (auto& c : iconCache_) {
            c.texture.reset();
            c.item = nullptr;
            c.blockId = 0;
            c.resolved = false;
        }
        iconsDirty_ = true;
    }

    void UiHotbarOverlay::layoutElements(float screenW, float screenH) {
        const float slotSize = SLOT_SIZE;
        const float gap = SLOT_GAP;
        const float bottomMargin = BOTTOM_MARGIN;
        const float totalW = SLOT_COUNT * slotSize + (SLOT_COUNT - 1) * gap;
        const float anchorX = -totalW * 0.5f;
        const float pad = 4.0f;

        const glm::vec2 reference{static_cast<float>(DEFAULT_WINDOW_WIDTH),
                                  static_cast<float>(DEFAULT_WINDOW_HEIGHT)};
        const auto anchor = [&reference](glm::vec2 pixelOffset) {
            return glm::vec2{0.5f + pixelOffset.x / reference.x,
                             1.0f + pixelOffset.y / reference.y};
        };
        const auto size = [&reference](glm::vec2 pixels) {
            return pixels / reference;
        };

        bg_.setAnchor(anchor({anchorX - pad, -slotSize - bottomMargin - pad}), {0.0f, 0.0f});
        bg_.setNormalizedSize(size({totalW + pad * 2.0f, slotSize + pad * 2.0f}));
        bg_.updateLayout(screenW, screenH);

        selection_.setAnchor(anchor({anchorX + selectedSlot_.load(std::memory_order_relaxed) * (slotSize + gap),
                                     -slotSize - bottomMargin}), {0.0f, 0.0f});
        selection_.setNormalizedSize(size({slotSize, slotSize}));
        selection_.updateLayout(screenW, screenH);

        for (int i = 0; i < SLOT_COUNT; ++i) {
            const float offsetX = anchorX + i * (slotSize + gap);
            slots_[i].setAnchor(anchor({offsetX, -slotSize - bottomMargin}), {0.0f, 0.0f});
            slots_[i].setNormalizedSize(size({slotSize, slotSize}));
            slots_[i].updateLayout(screenW, screenH);

            const float inset = 2.0f;
            slotIcons_[i].setAnchor(anchor({offsetX + inset, -slotSize - bottomMargin + inset}), {0.0f, 0.0f});
            slotIcons_[i].setNormalizedSize(size({slotSize - inset * 2.0f, slotSize - inset * 2.0f}));
            slotIcons_[i].updateLayout(screenW, screenH);

            countTexts_[i].setAnchor(anchor({offsetX + slotSize - 18.0f, -bottomMargin - 18.0f}), {0.0f, 0.0f});
            countTexts_[i].setNormalizedSize(size({16.0f, 14.0f}));
            countTexts_[i].updateLayout(screenW, screenH);
        }
    }

    void UiHotbarOverlay::selectSlot(UiWrapper& ui, int index) {
        UiGuard guard(ui);
        selectedSlot_ = ((index % SLOT_COUNT) + SLOT_COUNT) % SLOT_COUNT;

        const float slotSize = SLOT_SIZE;
        const float gap = SLOT_GAP;
        const float totalW = SLOT_COUNT * slotSize + (SLOT_COUNT - 1) * gap;
        const float anchorX = -totalW * 0.5f;
        const float offsetX = anchorX + selectedSlot_.load(std::memory_order_relaxed) * (slotSize + gap);
        const glm::vec2 reference{static_cast<float>(DEFAULT_WINDOW_WIDTH),
                                  static_cast<float>(DEFAULT_WINDOW_HEIGHT)};
        selection_.setAnchor({0.5f + offsetX / reference.x,
                              1.0f + (-slotSize - BOTTOM_MARGIN) / reference.y}, {0.0f, 0.0f});
        selection_.setNormalizedSize({slotSize / reference.x, slotSize / reference.y});
        const VkExtent2D extent = ui.getExtent();
        selection_.updateLayout(static_cast<float>(extent.width), static_cast<float>(extent.height));
    }

    void UiHotbarOverlay::setSlot(UiWrapper& ui, int index, const Item& item, int count) {
        if (index < 0 || index >= SLOT_COUNT) return;
        UiGuard guard(ui);
        slotStacks_[index].emplace(item, count);
        auto& cache = iconCache_[index];
        cache.texture.reset();
        cache.resolved = false;
        iconsDirty_ = true;
        refreshCountTexts(ui);
        ensureIconsResolved(ui);
    }

    void UiHotbarOverlay::refreshCountTexts(UiWrapper& ui) {
        UiGuard guard(ui);
        for (int i = 0; i < SLOT_COUNT; ++i) {
            const ItemStack* stack = getSlotStack(i);
            const int count = (stack && stack->getCount() > 1) ? stack->getCount() : 0;
            if (countCache_[i] == count) continue;
            countCache_[i] = count;
            countTexts_[i].setText(count > 0 ? std::to_string(count) : "");
        }
    }

    void UiHotbarOverlay::ensureIconsResolved(UiWrapper& ui) {
        // Only do work when a slot changed or we were never resolved.
        bool any = iconsDirty_;
        for (int i = 0; i < SLOT_COUNT; ++i) {
            const ItemStack* stack = getSlotStack(i);
            const Item* item = stack ? &stack->getItem() : nullptr;
            const Block* block = stack ? stack->getBlock() : nullptr;
            const uint64_t blockId = block ? block->getEncodedId() : 0;
            if (!iconCache_[i].resolved || iconCache_[i].item != item ||
                iconCache_[i].blockId != blockId) { any = true; break; }
        }
        if (!any) return;

        UiGuard guard(ui);
        for (int i = 0; i < SLOT_COUNT; ++i) {
            const ItemStack* stack = getSlotStack(i);
            const Item* item = stack ? &stack->getItem() : nullptr;
            const Block* block = stack ? stack->getBlock() : nullptr;
            const uint64_t blockId = block ? block->getEncodedId() : 0;
            if (iconCache_[i].resolved && iconCache_[i].item == item && iconCache_[i].blockId == blockId) {
                continue;
            }

            UiStyle style = resolveItemIconStyle(ui, i, item);
            iconCache_[i].item = item;
            iconCache_[i].blockId = blockId;
            iconCache_[i].resolved = true;
            if (iconStyles_[i].valid()) {
                iconStyles_[i].update(style);
            }
        }
        iconsDirty_ = false;
    }

    UiStyle UiHotbarOverlay::resolveItemIconStyle(UiWrapper& ui, int slot, const Item* item) {
        if (!item) return emptySlotStyle();

        // 1) BlockItem: render 3D block model (Minecraft inventory style) -> flattened 2D icon.
        if (const auto* blockItem = dynamic_cast<const BlockItem*>(item)) {
            return resolveBlockItemIcon(ui, slot, *blockItem);
        }

        // 2) Generic Item: stub for now (no non-block item icons yet).
        return resolveGenericItemIcon(*item);
    }

    UiStyle UiHotbarOverlay::resolveBlockItemIcon(UiWrapper& ui, int slot, const BlockItem& item) {
        const Block& block = item.getBlock();

        // Reuse cached texture if same block.
        auto& cache = iconCache_[slot];
        if (cache.resolved && cache.item == &item && cache.blockId == block.getEncodedId() && cache.texture.valid()) {
            return UiStyle{
                .mode = RenderMode::UiTexture,
                .color1 = {1.0f, 1.0f, 1.0f, 1.0f},
                .textureId = cache.texture.index(),
            };
        }

        // Render 3D cube (block model) to a 2D RGBA image once.
        const int iconSize = static_cast<int>(UiRenderer::UI_TEXTURE_SIZE);
        std::vector<unsigned char> rgba = renderBlockIconRgba(block, iconSize);
        bool hasVisiblePixels = false;
        for (size_t i = 3; i < rgba.size(); i += 4) {
            if (rgba[i] != 0) { hasVisiblePixels = true; break; }
        }
        if (!hasVisiblePixels) {
            return UiStyle{.mode = RenderMode::Solid, .color1 = {0.35f, 0.35f, 0.35f, 0.75f}};
        }
        cache.texture = ui.createUiTexture(rgba.data(), static_cast<uint32_t>(iconSize), static_cast<uint32_t>(iconSize));
        if (!cache.texture.valid()) {
            return UiStyle{
                .mode = RenderMode::Solid,
                .color1 = {0.35f, 0.35f, 0.35f, 0.75f},
            };
        }

        return UiStyle{
            .mode = RenderMode::UiTexture,
            .color1 = {1.0f, 1.0f, 1.0f, 1.0f},
            .textureId = cache.texture.index(),
        };
    }

    UiStyle UiHotbarOverlay::resolveGenericItemIcon(const Item& item) {
        // TODO: render item-specific 2D/3D icon when item models/textures exist.
        return UiStyle{
            .mode = RenderMode::Solid,
            .color1 = {0.35f, 0.35f, 0.35f, 0.35f},
        };
    }

} // namespace kc::engine
