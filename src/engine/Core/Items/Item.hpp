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

    protected:
        std::string name_;
    };

} // namespace kc::engine
