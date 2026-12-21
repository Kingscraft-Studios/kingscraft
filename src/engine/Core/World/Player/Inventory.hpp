#pragma once

#include "engine/Core/World/Player/Hotbar.hpp"
#include "engine/Core/World/Player/InventorySnapshot.hpp"
#include "engine/Core/Items/ItemStack.hpp"

#include <array>
#include <mutex>
#include <optional>

namespace kc::engine {

    class Item;

    // Authoritative player storage.
    //
    // Player owns Inventory; Inventory privately owns Hotbar. Hotbar holds the
    // first nine slots for real, Inventory holds the remaining storage slots.
    // There is no getHotbar(): every caller uses Inventory methods and
    // Inventory decides which storage the operation targets.
    class Inventory {
    public:
        static constexpr int SLOT_COUNT = InventorySnapshot::SLOT_COUNT;
        static constexpr int STORAGE_SLOT_COUNT = InventorySnapshot::INVENTORY_SLOT_COUNT;

        Inventory();

        void resetDefaults();

        // Global slot 0..8 -> Hotbar, 9..35 -> Inventory storage.
        void setSlot(const Item& item, int slot, int count = 1);
        void clearSlot(int slot);

        // Inventory chooses where items go across the whole inventory.
        bool canAccept(const Item& item) const;
        bool add(const Item& item, int count = 1);

        // Selection lives in Hotbar, but Inventory exposes the API.
        void selectSlot(int slot);
        int getSelectedSlot() const;

        // Public reads expose Item identity and count, never ItemStack itself.
        const Item* getSlotItem(int slot) const;
        int getSlotCount(int slot) const;
        const Item* getSelectedItem() const;
        int getSelectedCount() const;
        bool consumeSelected(int count = 1);

        InventorySnapshot snapshot() const;

    private:
        bool canAcceptStorageUnlocked(const Item& item) const;
        int fillMatchingStorageUnlocked(const Item& item, int count);
        int fillEmptyStorageUnlocked(const Item& item, int count);

        std::array<std::optional<ItemStack>, STORAGE_SLOT_COUNT> storage_;
        mutable std::mutex mutex_;
        Hotbar hotbar_;
    };

} // namespace kc::engine
