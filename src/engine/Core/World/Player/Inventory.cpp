#include "engine/Core/World/Player/Inventory.hpp"

#include "engine/Core/Items/Items.hpp"

#include <algorithm>

namespace kc::engine {

    Inventory::Inventory()
        : hotbar_(mutex_) {}

    void Inventory::resetDefaults() {
        std::lock_guard<std::mutex> lock(mutex_);

        for (auto& stack : storage_) stack.reset();
        hotbar_.resetUnlocked();

        const auto setFullHotbar = [this](int slot, const Item* item) {
            if (item) hotbar_.setSlotUnlocked(*item, slot, item->getMaxStackSize());
        };
        setFullHotbar(0, Items::GRASS_BLOCK);
        setFullHotbar(1, Items::DIRT);
        setFullHotbar(2, Items::STONE);
        setFullHotbar(3, Items::SAND);
        setFullHotbar(4, Items::SANDSTONE);
        setFullHotbar(5, Items::GRAVEL);
        // Hotbar slots 6..8 and all storage slots start empty.
    }

    void Inventory::setSlot(const Item& item, int slot, int count) {
        if (slot < 0 || slot >= SLOT_COUNT) return;

        std::lock_guard<std::mutex> lock(mutex_);
        if (slot < Hotbar::SLOT_COUNT) {
            hotbar_.setSlotUnlocked(item, slot, count);
        } else {
            storage_[slot - Hotbar::SLOT_COUNT].emplace(item, count);
        }
    }

    void Inventory::clearSlot(int slot) {
        if (slot < 0 || slot >= SLOT_COUNT) return;

        std::lock_guard<std::mutex> lock(mutex_);
        if (slot < Hotbar::SLOT_COUNT) {
            hotbar_.clearSlotUnlocked(slot);
        } else {
            storage_[slot - Hotbar::SLOT_COUNT].reset();
        }
    }

    bool Inventory::canAccept(const Item& item) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return hotbar_.canAcceptUnlocked(item) || canAcceptStorageUnlocked(item);
    }

    bool Inventory::add(const Item& item, int count) {
        if (count <= 0) return true;

        std::lock_guard<std::mutex> lock(mutex_);

        // Global slot order: matching stacks first, then empty stacks. Hotbar
        // (0..8) is always considered before Inventory storage (9..35).
        count = hotbar_.fillMatchingUnlocked(item, count);
        count = fillMatchingStorageUnlocked(item, count);
        count = hotbar_.fillEmptyUnlocked(item, count);
        count = fillEmptyStorageUnlocked(item, count);
        return count == 0;
    }

    void Inventory::selectSlot(int slot) {
        std::lock_guard<std::mutex> lock(mutex_);
        hotbar_.selectSlotUnlocked(slot);
    }

    int Inventory::getSelectedSlot() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return hotbar_.getSelectedSlotUnlocked();
    }

    const Item* Inventory::getSlotItem(int slot) const {
        if (slot < 0 || slot >= SLOT_COUNT) return nullptr;

        std::lock_guard<std::mutex> lock(mutex_);
        if (slot < Hotbar::SLOT_COUNT) return hotbar_.getSlotItemUnlocked(slot);

        const auto& stack = storage_[slot - Hotbar::SLOT_COUNT];
        return stack ? &stack->getItem() : nullptr;
    }

    int Inventory::getSlotCount(int slot) const {
        if (slot < 0 || slot >= SLOT_COUNT) return 0;

        std::lock_guard<std::mutex> lock(mutex_);
        if (slot < Hotbar::SLOT_COUNT) return hotbar_.getSlotCountUnlocked(slot);

        const auto& stack = storage_[slot - Hotbar::SLOT_COUNT];
        return stack ? stack->getCount() : 0;
    }

    const Item* Inventory::getSelectedItem() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return hotbar_.getSelectedItemUnlocked();
    }

    int Inventory::getSelectedCount() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return hotbar_.getSelectedCountUnlocked();
    }

    bool Inventory::consumeSelected(int count) {
        std::lock_guard<std::mutex> lock(mutex_);
        return hotbar_.consumeSelectedUnlocked(count);
    }

    InventorySnapshot Inventory::snapshot() const {
        std::lock_guard<std::mutex> lock(mutex_);

        InventorySnapshot out;
        hotbar_.writeSnapshotUnlocked(out);
        for (int i = 0; i < STORAGE_SLOT_COUNT; ++i) {
            if (!storage_[i]) continue;
            out.setStorageSlot(i, InventorySnapshot::Slot{
                &storage_[i]->getItem(), storage_[i]->getCount()});
        }
        return out;
    }

    bool Inventory::canAcceptStorageUnlocked(const Item& item) const {
        const int max = std::max(1, item.getMaxStackSize());
        for (const auto& stack : storage_) {
            if (!stack) return true;
            if (&stack->getItem() == &item && stack->getCount() < max) return true;
        }
        return false;
    }

    int Inventory::fillMatchingStorageUnlocked(const Item& item, int count) {
        if (count <= 0) return count;

        const int max = std::max(1, item.getMaxStackSize());
        for (auto& stack : storage_) {
            if (!stack || &stack->getItem() != &item || stack->getCount() >= max) continue;
            const int added = std::min(max - stack->getCount(), count);
            stack->setCount(stack->getCount() + added);
            count -= added;
            if (count == 0) break;
        }
        return count;
    }

    int Inventory::fillEmptyStorageUnlocked(const Item& item, int count) {
        if (count <= 0) return count;

        const int max = std::max(1, item.getMaxStackSize());
        for (auto& stack : storage_) {
            if (stack) continue;
            const int added = std::min(max, count);
            stack.emplace(item, added);
            count -= added;
            if (count == 0) break;
        }
        return count;
    }

} // namespace kc::engine
