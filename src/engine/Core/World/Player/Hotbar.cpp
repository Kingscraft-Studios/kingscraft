#include "engine/Core/World/Player/Hotbar.hpp"

#include "engine/Core/Items/ItemStack.hpp"

#include <algorithm>

namespace kc::engine {

    Hotbar::Hotbar(std::mutex& mutex)
        : mutex_(mutex) {}

    void Hotbar::setSlot(const Item& item, int slot, int count) {
        std::lock_guard<std::mutex> lock(mutex_);
        setSlotUnlocked(item, slot, count);
    }

    void Hotbar::clearSlot(int slot) {
        std::lock_guard<std::mutex> lock(mutex_);
        clearSlotUnlocked(slot);
    }

    void Hotbar::selectSlot(int slot) {
        std::lock_guard<std::mutex> lock(mutex_);
        selectSlotUnlocked(slot);
    }

    int Hotbar::getSelectedSlot() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return getSelectedSlotUnlocked();
    }

    const Item* Hotbar::getSlotItem(int slot) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return getSlotItemUnlocked(slot);
    }

    int Hotbar::getSlotCount(int slot) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return getSlotCountUnlocked(slot);
    }

    const Item* Hotbar::getSelectedItem() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return getSelectedItemUnlocked();
    }

    int Hotbar::getSelectedCount() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return getSelectedCountUnlocked();
    }

    bool Hotbar::canAccept(const Item& item) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return canAcceptUnlocked(item);
    }

    void Hotbar::add(const Item& item, int count) {
        std::lock_guard<std::mutex> lock(mutex_);
        count = fillMatchingUnlocked(item, count);
        fillEmptyUnlocked(item, count);
    }

    bool Hotbar::consumeSelected(int count) {
        std::lock_guard<std::mutex> lock(mutex_);
        return consumeSelectedUnlocked(count);
    }

    void Hotbar::setSlotUnlocked(const Item& item, int slot, int count) {
        if (slot < 0 || slot >= SLOT_COUNT) return;
        slots_[slot].emplace(item, count);
    }

    void Hotbar::clearSlotUnlocked(int slot) {
        if (slot < 0 || slot >= SLOT_COUNT) return;
        slots_[slot].reset();
    }

    void Hotbar::selectSlotUnlocked(int slot) {
        selectedSlot_ = ((slot % SLOT_COUNT) + SLOT_COUNT) % SLOT_COUNT;
    }

    int Hotbar::getSelectedSlotUnlocked() const {
        return selectedSlot_;
    }

    const Item* Hotbar::getSlotItemUnlocked(int slot) const {
        if (slot < 0 || slot >= SLOT_COUNT || !slots_[slot]) return nullptr;
        return &slots_[slot]->getItem();
    }

    int Hotbar::getSlotCountUnlocked(int slot) const {
        if (slot < 0 || slot >= SLOT_COUNT || !slots_[slot]) return 0;
        return slots_[slot]->getCount();
    }

    const Item* Hotbar::getSelectedItemUnlocked() const {
        if (selectedSlot_ < 0 || selectedSlot_ >= SLOT_COUNT) return nullptr;
        return slots_[selectedSlot_] ? &slots_[selectedSlot_]->getItem() : nullptr;
    }

    int Hotbar::getSelectedCountUnlocked() const {
        if (selectedSlot_ < 0 || selectedSlot_ >= SLOT_COUNT) return 0;
        return slots_[selectedSlot_] ? slots_[selectedSlot_]->getCount() : 0;
    }

    bool Hotbar::canAcceptUnlocked(const Item& item) const {
        const int max = std::max(1, item.getMaxStackSize());
        for (const auto& stack : slots_) {
            if (!stack) return true;
            if (&stack->getItem() == &item && stack->getCount() < max) return true;
        }
        return false;
    }

    int Hotbar::fillMatchingUnlocked(const Item& item, int count) {
        if (count <= 0) return count;

        const int max = std::max(1, item.getMaxStackSize());
        for (auto& stack : slots_) {
            if (!stack || &stack->getItem() != &item || stack->getCount() >= max) continue;
            const int added = std::min(max - stack->getCount(), count);
            stack->setCount(stack->getCount() + added);
            count -= added;
            if (count == 0) break;
        }
        return count;
    }

    int Hotbar::fillEmptyUnlocked(const Item& item, int count) {
        if (count <= 0) return count;

        const int max = std::max(1, item.getMaxStackSize());
        for (auto& stack : slots_) {
            if (stack) continue;
            const int added = std::min(max, count);
            stack.emplace(item, added);
            count -= added;
            if (count == 0) break;
        }
        return count;
    }

    bool Hotbar::consumeSelectedUnlocked(int count) {
        if (count <= 0) return true;
        if (selectedSlot_ < 0 || selectedSlot_ >= SLOT_COUNT) return false;

        auto& stack = slots_[selectedSlot_];
        if (!stack || stack->getCount() < count) return false;

        const int remaining = stack->getCount() - count;
        if (remaining <= 0) stack.reset();
        else stack->setCount(remaining);
        return true;
    }

    void Hotbar::resetUnlocked() {
        for (auto& stack : slots_) stack.reset();
        selectedSlot_ = 0;
    }

    void Hotbar::writeSnapshotUnlocked(InventorySnapshot& out) const {
        for (int i = 0; i < SLOT_COUNT; ++i) {
            if (!slots_[i]) continue;
            out.setHotbarSlot(i, InventorySnapshot::Slot{
                &slots_[i]->getItem(), slots_[i]->getCount()});
        }
        out.setSelectedSlot(selectedSlot_);
    }

} // namespace kc::engine
