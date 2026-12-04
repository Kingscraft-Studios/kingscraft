#pragma once

#include "engine/UI/Overlay/UiOverlay.hpp"
#include "engine/UI/Engine/UiStyleHandle.hpp"
#include "engine/UI/Elements/UiRect.hpp"
#include "engine/UI/Elements/UiTextBlock.hpp"
#include "engine/UI/Elements/UiImage.hpp"
#include "engine/UI/Elements/UiGroup.hpp"
#include "engine/Core/RegistryKey.hpp"
#include <atomic>

namespace kc::engine { class Block; }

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
        // Recomputes the block-icon texture layers after a registry reload and
        // patches the existing styles in place (no pool growth).
        void refresh(UiWrapper& ui);

        void resize(float screenW, float screenH) override;
        void selectSlot(UiWrapper& ui, int index);
        int getSelectedSlot() const { return selectedSlot_.load(std::memory_order_relaxed); }

        const RegistryKey<Block>& getSlotBlock(int slot) const {
            static const RegistryKey<Block> invalid;
            return (slot >= 0 && slot < SLOT_COUNT) ? slotBlocks_[slot] : invalid;
        }

    private:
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

        RegistryKey<Block> slotBlocks_[SLOT_COUNT] = {};

        UiStyleHandle bgStyle_;
        UiStyleHandle slotStyle_;
        UiStyleHandle selectionStyle_;
        UiStyleHandle iconStyles_[SLOT_COUNT];
    };

} // namespace kc::engine
