#include "engine/Core/Items/ItemStack.hpp"

#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Items/BlockItem.hpp"

#include <cassert>

namespace kc::engine {

    ItemStack::ItemStack(const Item& item, int count)
        : item_(&item), count_(clampCount(count, item.getMaxStackSize())) {
        assert(item_ != nullptr);
    }

    int ItemStack::getMaxStackSize() const {
        return item_->getMaxStackSize();
    }

    void ItemStack::setCount(int count) {
        count_ = clampCount(count, getMaxStackSize());
    }

    const Block* ItemStack::getBlock() const {
        if (const auto* blockItem = dynamic_cast<const BlockItem*>(item_)) {
            return &blockItem->getBlock();
        }
        return nullptr;
    }

} // namespace kc::engine
