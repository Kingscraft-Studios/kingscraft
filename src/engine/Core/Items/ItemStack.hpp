#pragma once

#include "engine/Core/Items/Item.hpp"

namespace kc::engine {

    class Block;

    // One pile of an Item type: a non-owning reference to the shared Item plus
    // a count. Item is the shared type definition; ItemStack is one instance of
    // that type in a slot. A stack always has an item and a count of at least 1.
    class ItemStack {
    public:
        explicit ItemStack(const Item& item, int count = 1);

        const Item& getItem() const { return *item_; }
        int getCount() const { return count_; }

        // Shared property of the Item, not of this pile.
        int getMaxStackSize() const;

        void setCount(int count);

        // Narrowing helper: nullptr when the item is not backed by a BlockItem.
        // The block itself stays owned by the BlockItem.
        const Block* getBlock() const;

    private:
        // Non-owning: the Item belongs to the registry. A pointer keeps stacks
        // copyable/assignable like values while preserving reference semantics.
        const Item* item_;
        int count_;

        // A zero-sized stack must not exist, so invalid counts collapse to 1.
        // Counts above the item's max stack size are clamped to it.
        static int clampCount(int count, int max) {
            const int limit = max > 0 ? max : 1;
            if (count <= 0) return 1;
            return count > limit ? limit : count;
        }
    };

} // namespace kc::engine
