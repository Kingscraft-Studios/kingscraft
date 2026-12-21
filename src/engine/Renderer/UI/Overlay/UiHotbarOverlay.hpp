#pragma once

#include "engine/Renderer/UI/Overlay/UiOverlay.hpp"
#include "engine/Renderer/UI/Engine/UiStyleHandle.hpp"
#include "engine/Renderer/UI/Engine/UiTextureHandle.hpp"
#include "engine/Renderer/UI/Elements/UiRect.hpp"
#include "engine/Renderer/UI/Elements/UiImage.hpp"
#include "engine/Renderer/UI/Elements/UiGroup.hpp"
#include "engine/Renderer/UI/Elements/UiTextBlock.hpp"
#include "engine/Core/World/Player/InventorySnapshot.hpp"
#include <cstdint>
#include <unordered_map>

namespace kc::engine { class Block; class BlockItem; }

namespace kc::engine {

    class UiWrapper;

    // Pure view of the Player's Inventory-owned Hotbar. It never owns stacks;
    // tick() copies an InventorySnapshot from GameLogic and updates UI elements.
    class UiHotbarOverlay : public UiOverlay {
    public:
        static constexpr int SLOT_COUNT = InventorySnapshot::HOTBAR_SLOT_COUNT;
        static constexpr float SLOT_SIZE = 40.0f;
        static constexpr float SLOT_GAP = 4.0f;
        static constexpr float BOTTOM_MARGIN = 20.0f;

        UiHotbarOverlay() = default;
        ~UiHotbarOverlay() = default;

        void init(UiWrapper& ui, float screenW, float screenH) override;
        void cleanup(UiWrapper& ui) override;
        void tick(UiWrapper& ui, double dt) override;

    private:
        struct SlotIconCache {
            const Item* item = nullptr;
            const Block* block = nullptr; // valid for BlockItem icons
            bool resolved = false;
        };

        void layoutElements(float screenW, float screenH);
        void updateSelection(UiWrapper& ui);
        void refreshCountTexts(UiWrapper& ui);
        void ensureIconsResolved(UiWrapper& ui);
        UiStyle resolveItemIconStyle(UiWrapper& ui, const Item* item);
        UiStyle resolveBlockItemIcon(UiWrapper& ui, const BlockItem& item);
        UiStyle resolveGenericItemIcon(const Item& item); // stub for non-block items

        UiGroup group_;
        UiRect bg_;
        UiRect selection_;
        UiRect slots_[SLOT_COUNT];
        UiImage slotIcons_[SLOT_COUNT];
        UiTextBlock countTexts_[SLOT_COUNT];

        // Last published full-inventory snapshot; the overlay reads only its
        // Hotbar section and uses the rest only for change detection.
        InventorySnapshot view_;
        SlotIconCache iconCache_[SLOT_COUNT];
        std::unordered_map<const Block*, UiTextureHandle> blockIconTextures_;
        int countCache_[SLOT_COUNT] = {};

        UiStyleHandle bgStyle_;
        UiStyleHandle slotStyle_;
        UiStyleHandle selectionStyle_;
        UiStyleHandle iconStyles_[SLOT_COUNT];
        UiStyleHandle countStyle_;
    };

} // namespace kc::engine
