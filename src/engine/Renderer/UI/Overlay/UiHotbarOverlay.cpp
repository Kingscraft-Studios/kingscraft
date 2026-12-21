#include "engine/Renderer/UI/Overlay/UiHotbarOverlay.hpp"
#include "engine/Util/StringUtils.hpp"
#include "engine/Renderer/UI/UiWrapper.hpp"
#include "engine/Renderer/UI/Engine/UiStyle.hpp"
#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Items/BlockItem.hpp"
#include "engine/Core/Config/Constants.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Threading/Threads/Kingscraft.hpp"
#include "engine/Core/World/World.hpp"
#include "engine/Core/World/WorldManager.hpp"
#include "engine/Renderer/UI/Engine/UiRenderer.hpp"
#include "../Engine/UiBlockIconRenderer.hpp"
#include <glm/glm.hpp>

#include <string>
#include <utility>
#include <vector>

namespace kc::engine {

    namespace {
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

        // UI styles start empty; the first tick publishes the model snapshot.
        for (int i = 0; i < SLOT_COUNT; ++i) {
            iconStyles_[i] = ui.createStyle(emptySlotStyle());
        }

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

        layoutElements(screenW, screenH);
        group_.addToWrapper(ui);

        // Inventory owns the default loadout; read it through the same path
        // used every frame instead of duplicating items in the view.
        tick(ui, 0.0);
    }

    void UiHotbarOverlay::tick(UiWrapper& ui, double dt) {
        (void)dt;
        World* world = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!world) return;

        const InventorySnapshot next = world->getPlayer().getInventory().snapshot();
        const bool selectionChanged = next.getSelectedSlot() != view_.getSelectedSlot();
        view_ = next;

        if (selectionChanged) updateSelection(ui);
        refreshCountTexts(ui);
        ensureIconsResolved(ui);
    }

    void UiHotbarOverlay::cleanup(UiWrapper& ui) {
        group_.removeFromWrapper(ui);
        UiGuard guard(ui);
        for (int i = 0; i < SLOT_COUNT; ++i) {
            countTexts_[i].setText("");
            countCache_[i] = 0;
        }
        for (auto& c : iconCache_) {
            c.item = nullptr;
            c.block = nullptr;
            c.resolved = false;
        }
        blockIconTextures_.clear();
        view_ = InventorySnapshot{};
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

        selection_.setAnchor(anchor({anchorX + view_.getSelectedSlot() * (slotSize + gap),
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

    void UiHotbarOverlay::updateSelection(UiWrapper& ui) {
        UiGuard guard(ui);

        const float slotSize = SLOT_SIZE;
        const float gap = SLOT_GAP;
        const float totalW = SLOT_COUNT * slotSize + (SLOT_COUNT - 1) * gap;
        const float anchorX = -totalW * 0.5f;
        const float offsetX = anchorX + view_.getSelectedSlot() * (slotSize + gap);
        const glm::vec2 reference{static_cast<float>(DEFAULT_WINDOW_WIDTH),
                                  static_cast<float>(DEFAULT_WINDOW_HEIGHT)};
        selection_.setAnchor({0.5f + offsetX / reference.x,
                              1.0f + (-slotSize - BOTTOM_MARGIN) / reference.y}, {0.0f, 0.0f});
        selection_.setNormalizedSize({slotSize / reference.x, slotSize / reference.y});
        const VkExtent2D extent = ui.getExtent();
        selection_.updateLayout(static_cast<float>(extent.width), static_cast<float>(extent.height));
    }

    void UiHotbarOverlay::refreshCountTexts(UiWrapper& ui) {
        UiGuard guard(ui);
        for (int i = 0; i < SLOT_COUNT; ++i) {
            const auto& slot = view_.getHotbarSlot(i);
            const int count = slot.item && slot.count > 1 ? slot.count : 0;
            if (countCache_[i] == count) continue;
            countCache_[i] = count;
            countTexts_[i].setText(count > 0 ? std::to_string(count) : "");
        }
    }

    void UiHotbarOverlay::ensureIconsResolved(UiWrapper& ui) {
        // Compare against the last published snapshot, never live stacks.
        bool any = false;
        for (int i = 0; i < SLOT_COUNT; ++i) {
            const Item* item = view_.getHotbarSlot(i).item;
            const auto* blockItem = item ? dynamic_cast<const BlockItem*>(item) : nullptr;
            const Block* block = blockItem ? &blockItem->getBlock() : nullptr;
            if (!iconCache_[i].resolved || iconCache_[i].item != item ||
                iconCache_[i].block != block) { any = true; break; }
        }
        if (!any) return;

        UiGuard guard(ui);
        for (int i = 0; i < SLOT_COUNT; ++i) {
            const Item* item = view_.getHotbarSlot(i).item;
            const auto* blockItem = item ? dynamic_cast<const BlockItem*>(item) : nullptr;
            const Block* block = blockItem ? &blockItem->getBlock() : nullptr;
            if (iconCache_[i].resolved && iconCache_[i].item == item && iconCache_[i].block == block) {
                continue;
            }

            UiStyle style = resolveItemIconStyle(ui, item);
            iconCache_[i].item = item;
            iconCache_[i].block = block;
            iconCache_[i].resolved = true;
            if (iconStyles_[i].valid()) {
                iconStyles_[i].update(style);
            }
        }
    }

    UiStyle UiHotbarOverlay::resolveItemIconStyle(UiWrapper& ui, const Item* item) {
        if (!item) return emptySlotStyle();

        // 1) BlockItem: render 3D block model (Minecraft inventory style) -> flattened 2D icon.
        if (const auto* blockItem = dynamic_cast<const BlockItem*>(item)) {
            return resolveBlockItemIcon(ui, *blockItem);
        }

        // 2) Generic Item: stub for now (no non-block item icons yet).
        return resolveGenericItemIcon(*item);
    }

    UiStyle UiHotbarOverlay::resolveBlockItemIcon(UiWrapper& ui, const BlockItem& item) {
        const Block& block = item.getBlock();

        // Reuse the same uploaded icon for every stack of this block.
        auto cachedTexture = blockIconTextures_.find(&block);
        if (cachedTexture != blockIconTextures_.end() && cachedTexture->second.valid()) {
            return UiStyle{
                .mode = RenderMode::UiTexture,
                .color1 = {1.0f, 1.0f, 1.0f, 1.0f},
                .textureId = cachedTexture->second.index(),
            };
        }

        // Render 3D cube (block model) to a 2D RGBA image once.
        const int iconSize = static_cast<int>(UiRenderer::UI_TEXTURE_SIZE);
        std::vector<unsigned char> rgba = UiBlockIconRenderer::render(block, iconSize);
        bool hasVisiblePixels = false;
        for (size_t i = 3; i < rgba.size(); i += 4) {
            if (rgba[i] != 0) { hasVisiblePixels = true; break; }
        }
        if (!hasVisiblePixels) {
            return UiStyle{.mode = RenderMode::Solid, .color1 = {0.35f, 0.35f, 0.35f, 0.75f}};
        }
        UiTextureHandle texture = ui.createUiTexture(rgba.data(), static_cast<uint32_t>(iconSize), static_cast<uint32_t>(iconSize));
        if (!texture.valid()) {
            return UiStyle{
                .mode = RenderMode::Solid,
                .color1 = {0.35f, 0.35f, 0.35f, 0.75f},
            };
        }
        cachedTexture = blockIconTextures_.try_emplace(&block, std::move(texture)).first;

        return UiStyle{
            .mode = RenderMode::UiTexture,
            .color1 = {1.0f, 1.0f, 1.0f, 1.0f},
            .textureId = cachedTexture->second.index(),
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
