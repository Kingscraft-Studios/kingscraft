#pragma once

#include "engine/Renderer/UI/Overlay/UiOverlay.hpp"
#include "engine/Renderer/UI/Engine/UiStyleHandle.hpp"
#include "engine/Renderer/UI/Engine/UiTextureHandle.hpp"
#include "engine/Renderer/UI/Elements/UiRect.hpp"
#include "engine/Renderer/UI/Elements/UiTextBlock.hpp"
#include "engine/Renderer/UI/Elements/UiImage.hpp"
#include "engine/Renderer/UI/Elements/UiGroup.hpp"
#include <atomic>
#include <cstdint>

namespace kc::engine { class Item; class BlockItem; }

namespace kc::engine {

    class UiWrapper;

    class UiHotbarOverlay : public UiOverlay {
    public:
        static constexpr int SLOT_COUNT = 9;
        static constexpr float SLOT_SIZE = 40.0f;
        static constexpr float SLOT_GAP = 4.0f;
        static constexpr float BOTTOM_MARGIN = 20.0f;

        UiHotbarOverlay() = default;
        ~UiHotbarOverlay() = default;

        void init(UiWrapper& ui, float screenW, float screenH) override;
        void cleanup(UiWrapper& ui) override;

        void selectSlot(UiWrapper& ui, int index);
        void setSlot(UiWrapper& ui, int index, const Item* item);
        int getSelectedSlot() const { return selectedSlot_.load(std::memory_order_acquire); }

        // Slots hold items, not blocks. Callers that need a block (placement,
        // block icons) narrow to BlockItem themselves.
        const Item* getSlotItem(int slot) const;

    private:
        struct SlotIconCache {
            const Item* item = nullptr;
            uint64_t blockId = 0; // valid for BlockItem icons
            bool resolved = false;
            UiTextureHandle texture;
        };

        void assignDefaultItems();
        void layoutElements(float screenW, float screenH);
        void ensureIconsResolved(UiWrapper& ui);
        UiStyle resolveItemIconStyle(UiWrapper& ui, int slot, const Item* item);
        UiStyle resolveBlockItemIcon(UiWrapper& ui, int slot, const BlockItem& item);
        UiStyle resolveGenericItemIcon(const Item& item); // stub for non-block items

        UiGroup group_;
        std::atomic<int> selectedSlot_{0};
        UiRect bg_;
        UiRect selection_;
        UiRect slots_[SLOT_COUNT];
        UiImage slotIcons_[SLOT_COUNT];
        UiTextBlock slotNumbers_[SLOT_COUNT];

        const Item* slotItems_[SLOT_COUNT] = {};
        SlotIconCache iconCache_[SLOT_COUNT];
        bool iconsDirty_ = true;

        UiStyleHandle bgStyle_;
        UiStyleHandle slotStyle_;
        UiStyleHandle selectionStyle_;
        UiStyleHandle iconStyles_[SLOT_COUNT];
    };

} // namespace kc::engine
