#pragma once

#include "engine/Core/World/Player/InventorySnapshot.hpp"
#include "engine/Core/Items/ItemStack.hpp"

#include <array>
#include <mutex>
#include <optional>

namespace kc::engine {

    class Item;

    // Owns the first nine item slots and the selected index. Inventory owns
    // one Hotbar but does not expose it; Inventory's public methods decide
    // whether an operation targets these slots or Inventory storage.
    class Hotbar {
    public:
        static constexpr int SLOT_COUNT = InventorySnapshot::HOTBAR_SLOT_COUNT;

        // The mutex is shared with Inventory so a single lock covers both
        // storages while a snapshot is built.
        explicit Hotbar(std::mutex& mutex);

        void setSlot(const Item& item, int slot, int count = 1);
        void clearSlot(int slot);

        void selectSlot(int slot);
        int getSelectedSlot() const;

        // Public reads expose Item identity and count, never ItemStack itself.
        const Item* getSlotItem(int slot) const;
        int getSlotCount(int slot) const;
        const Item* getSelectedItem() const;
        int getSelectedCount() const;

        bool canAccept(const Item& item) const;
        void add(const Item& item, int count = 1);
        bool consumeSelected(int count = 1);

    private:
        friend class Inventory;

        void setSlotUnlocked(const Item& item, int slot, int count);
        void clearSlotUnlocked(int slot);
        void selectSlotUnlocked(int slot);
        int getSelectedSlotUnlocked() const;
        const Item* getSlotItemUnlocked(int slot) const;
        int getSlotCountUnlocked(int slot) const;
        const Item* getSelectedItemUnlocked() const;
        int getSelectedCountUnlocked() const;
        bool canAcceptUnlocked(const Item& item) const;
        int fillMatchingUnlocked(const Item& item, int count);
        int fillEmptyUnlocked(const Item& item, int count);
        bool consumeSelectedUnlocked(int count);
        void resetUnlocked();
        void writeSnapshotUnlocked(InventorySnapshot& out) const;

        std::mutex& mutex_;
        std::array<std::optional<ItemStack>, SLOT_COUNT> slots_;
        int selectedSlot_ = 0;
    };

} // namespace kc::engine
