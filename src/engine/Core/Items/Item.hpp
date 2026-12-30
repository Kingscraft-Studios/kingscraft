#pragma once

#include <string>

namespace kc::engine {

    // Identity/common base for an inventory item. Block-backed items derive from
    // this and keep their block link separately in BlockItem.
    class Item {
    public:
        explicit Item(const std::string& name)
            : name_(name) {}

        virtual ~Item() = default;

        const std::string& getName() const { return name_; }

        // Shared property of the item type. ItemStack enforces this as its
        // maximum count; non-block items can override it later (e.g. 1).
        virtual int getMaxStackSize() const { return 64; }

    protected:
        std::string name_;
    };

} // namespace kc::engine
