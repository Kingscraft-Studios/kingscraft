#include "engine/Renderer/UI/Overlay/UiHotbarOverlay.hpp"
#include "engine/Util/StringUtils.hpp"
#include "engine/Renderer/UI/UiWrapper.hpp"
#include "engine/Renderer/UI/Engine/UiStyle.hpp"
#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/Blocks/Block.hpp"
#include <string>

namespace kc::engine {

    void UiHotbarOverlay::init(UiWrapper& ui, float screenW, float screenH) {
        screenW_ = screenW;
        screenH_ = screenH;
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

        // Register icon styles: texture-block slots use block textures, the
        // rest are solid
        const Block* grass = Blocks::GRASS_BLOCK;
        const Block* dirt = Blocks::DIRT;
        const Block* stone = Blocks::STONE;
        const Block* sand = Blocks::SAND;
        const Block* sandstone = Blocks::SANDSTONE;
        const Block* gravel = Blocks::GRAVEL;
        const Block* water = Blocks::WATER;
        slotBlocks_[0] = Blocks::GRASS_BLOCK;
        slotBlocks_[1] = Blocks::DIRT;
        slotBlocks_[2] = Blocks::STONE;
        slotBlocks_[3] = Blocks::SAND;
        slotBlocks_[4] = Blocks::SANDSTONE;
        slotBlocks_[5] = Blocks::GRAVEL;
        slotBlocks_[6] = Blocks::WATER;

        auto iconLayer = [](const Block* block) -> int {
            if (!block) return 0;
            const Quad* side = block->getModel().findQuad(FaceDir::PosX);
            return block->getTextureBaseOffset() + (side ? side->tileIndex : 0);
        };

        int layers[7] = {
            iconLayer(grass),
            iconLayer(dirt),
            iconLayer(stone),
            iconLayer(sand),
            iconLayer(sandstone),
            iconLayer(gravel),
            iconLayer(water),
        };

        for (int i = 0; i < SLOT_COUNT; ++i) {
            if (i < 7) {
                iconStyles_[i] = ui.createStyle(UiStyle{
                    .mode = RenderMode::Texture,
                    .color1 = {1.0f, 1.0f, 1.0f, 1.0f},
                    .textureLayer = static_cast<float>(layers[i]),
                });
            } else {
                iconStyles_[i] = ui.createStyle(UiStyle{
                    .mode = RenderMode::Solid,
                    .color1 = {0.3f, 0.3f, 0.3f, 0.5f},
                });
            }
        }

        float totalW = totalWidth();
        float anchorX = -totalW / 2.0f;
        float pad = 4.0f;

        bg_.setAnchor({0.5f, 1.0f}, {anchorX - pad, -SLOT_SIZE - BOTTOM_MARGIN - pad});
        bg_.setSize({totalW + pad * 2, SLOT_SIZE + pad * 2});
        bg_.setStyleIndex(bgStyle_.index());
        bg_.setName("HotbarBg");
        group_.add(&bg_);

        selection_.setAnchor({0.5f, 1.0f}, {anchorX, -SLOT_SIZE - BOTTOM_MARGIN});
        selection_.setSize({SLOT_SIZE, SLOT_SIZE});
        selection_.setStyleIndex(selectionStyle_.index());
        selection_.setName("HotbarSel");
        group_.add(&selection_);

        for (int i = 0; i < SLOT_COUNT; ++i) {
            float offsetX = anchorX + i * (SLOT_SIZE + SLOT_GAP);

            slots_[i].setAnchor({0.5f, 1.0f}, {offsetX, -SLOT_SIZE - BOTTOM_MARGIN});
            slots_[i].setSize({SLOT_SIZE, SLOT_SIZE});
            slots_[i].setStyleIndex(slotStyle_.index());
            slots_[i].setName(StringUtils::build("HotbarSlot_{}", i));
            group_.add(&slots_[i]);

            slotIcons_[i].setAnchor({0.5f, 1.0f}, {offsetX + 2, -SLOT_SIZE - BOTTOM_MARGIN + 2});
            slotIcons_[i].setSize({SLOT_SIZE - 4, SLOT_SIZE - 4});
            slotIcons_[i].setStyleIndex(iconStyles_[i].index());
            slotIcons_[i].setName(StringUtils::build("HotbarIcon_{}", i));
            group_.add(&slotIcons_[i]);

            slotNumbers_[i].setAnchor({0.5f, 1.0f}, {offsetX + 4, -SLOT_SIZE - BOTTOM_MARGIN + 4});
            slotNumbers_[i].setSize({16, 16});
            slotNumbers_[i].setText(StringUtils::build("{}", (i + 1) % 10));
            slotNumbers_[i].setFont("default");
            slotNumbers_[i].setFontSize(12.0f);
            slotNumbers_[i].setColor({1.0f, 1.0f, 1.0f, 0.7f});
            slotNumbers_[i].setStyleIndex(slotStyle_.index());
            slotNumbers_[i].setName(StringUtils::build("HotbarNum_{}", i));
            group_.add(&slotNumbers_[i]);
        }

        group_.addToWrapper(ui);
    }

    void UiHotbarOverlay::refresh(UiWrapper& ui) {
        UiGuard guard(ui);

        auto iconLayer = [](const Block* block) -> int {
            if (!block) return 0;
            const Quad* side = block->getModel().findQuad(FaceDir::PosX);
            return block->getTextureBaseOffset() + (side ? side->tileIndex : 0);
        };

        int layers[7] = {
            iconLayer(Blocks::GRASS_BLOCK),
            iconLayer(Blocks::DIRT),
            iconLayer(Blocks::STONE),
            iconLayer(Blocks::SAND),
            iconLayer(Blocks::SANDSTONE),
            iconLayer(Blocks::GRAVEL),
            iconLayer(Blocks::WATER),
        };

        for (int i = 0; i < 7; ++i) {
            iconStyles_[i].update(UiStyle{
                .mode = RenderMode::Texture,
                .color1 = {1.0f, 1.0f, 1.0f, 1.0f},
                .textureLayer = static_cast<float>(layers[i]),
            });
        }
    }

    void UiHotbarOverlay::cleanup(UiWrapper& ui) {
        group_.removeFromWrapper(ui);
    }

    void UiHotbarOverlay::resize(float screenW, float screenH) {
        screenW_ = screenW;
        screenH_ = screenH;
    }

    void UiHotbarOverlay::selectSlot(UiWrapper& ui, int index) {
        UiGuard guard(ui);
        selectedSlot_ = ((index % SLOT_COUNT) + SLOT_COUNT) % SLOT_COUNT;

        float totalW = totalWidth();
        float anchorX = -totalW / 2.0f;
        float offsetX = anchorX + selectedSlot_.load(std::memory_order_relaxed) * (SLOT_SIZE + SLOT_GAP);
        selection_.setPixelOffset({offsetX, -SLOT_SIZE - BOTTOM_MARGIN});
        selection_.updateLayout(screenW_, screenH_);
    }

} // namespace kc::engine
