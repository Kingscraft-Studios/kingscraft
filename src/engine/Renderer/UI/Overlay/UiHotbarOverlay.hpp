#pragma once

#include "engine/Renderer/UI/Overlay/UiOverlay.hpp"
#include "engine/Renderer/UI/Engine/UiStyleHandle.hpp"
#include "engine/Renderer/UI/Elements/UiRect.hpp"
#include "engine/Renderer/UI/Elements/UiTextBlock.hpp"
#include "engine/Renderer/UI/Elements/UiImage.hpp"
#include "engine/Renderer/UI/Elements/UiGroup.hpp"
#include <atomic>

namespace kc::engine { class Item; }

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

        void resize(float screenW, float screenH) override;
        void selectSlot(UiWrapper& ui, int index);
        int getSelectedSlot() const { return selectedSlot_.load(std::memory_order_relaxed); }

        // Slots hold items, not blocks. Callers that need a block (placement,
        // block icons) narrow to BlockItem themselves.
        const Item* getSlotItem(int slot) const;

    private:
        void assignDefaultItems();

        float totalWidth() const {
            return SLOT_COUNT * SLOT_SIZE + (SLOT_COUNT - 1) * SLOT_GAP;
        }

        UiGroup group_;
        std::atomic<int> selectedSlot_{0};
        float screenW_ = 0.0f;
        float screenH_ = 0.0f;

        UiRect bg_;
        UiRect selection_;
        UiRect slots_[SLOT_COUNT];
        UiImage slotIcons_[SLOT_COUNT];
        UiTextBlock slotNumbers_[SLOT_COUNT];

        const Item* slotItems_[SLOT_COUNT] = {};

        UiStyleHandle bgStyle_;
        UiStyleHandle slotStyle_;
        UiStyleHandle selectionStyle_;
        UiStyleHandle iconStyles_[SLOT_COUNT];
    };

} // namespace kc::engine
