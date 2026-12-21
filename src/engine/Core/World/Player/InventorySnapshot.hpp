#pragma once

#include <array>

namespace kc::engine {

    class Item;
    class Inventory;
    class Hotbar;

    // Thread-safe read-only view of the whole player inventory: nine Hotbar
    // slots, the remaining Inventory storage slots, and the selected Hotbar
    // index. GameLogic publishes one of these; the UI only reads it.
    class InventorySnapshot {
    public:
        static constexpr int HOTBAR_SLOT_COUNT = 9;
        static constexpr int INVENTORY_SLOT_COUNT = 27;
        static constexpr int SLOT_COUNT = HOTBAR_SLOT_COUNT + INVENTORY_SLOT_COUNT;

        struct Slot {
            const Item* item = nullptr;
            int count = 0;

            bool empty() const { return item == nullptr; }
        };

        const Slot& getHotbarSlot(int slot) const {
            if (slot < 0 || slot >= HOTBAR_SLOT_COUNT) return emptySlot();
            return hotbarSlots_[slot];
        }

        const Slot& getStorageSlot(int slot) const {
            if (slot < 0 || slot >= INVENTORY_SLOT_COUNT) return emptySlot();
            return storageSlots_[slot];
        }

        // Global slot view: 0..8 are Hotbar, 9..35 are Inventory storage.
        const Slot& getSlot(int slot) const {
            if (slot < 0 || slot >= SLOT_COUNT) return emptySlot();
            if (slot < HOTBAR_SLOT_COUNT) return hotbarSlots_[slot];
            return storageSlots_[slot - HOTBAR_SLOT_COUNT];
        }

        int getSelectedSlot() const { return selectedSlot_; }

        const Slot& getSelectedSlotStack() const {
            return getHotbarSlot(selectedSlot_);
        }

    private:
        friend class Inventory;
        friend class Hotbar;

        void setHotbarSlot(int slot, const Slot& value) {
            if (slot < 0 || slot >= HOTBAR_SLOT_COUNT) return;
            hotbarSlots_[slot] = value;
        }

        void setStorageSlot(int slot, const Slot& value) {
            if (slot < 0 || slot >= INVENTORY_SLOT_COUNT) return;
            storageSlots_[slot] = value;
        }

        void setSelectedSlot(int slot) { selectedSlot_ = slot; }

        static const Slot& emptySlot() {
            static const Slot empty{};
            return empty;
        }

        std::array<Slot, HOTBAR_SLOT_COUNT> hotbarSlots_{};
        std::array<Slot, INVENTORY_SLOT_COUNT> storageSlots_{};
        int selectedSlot_ = 0;
    };

} // namespace kc::engine
