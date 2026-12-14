#pragma once

#include "engine/Core/Items/Item.hpp"
#include <string>

namespace kc::engine {

    class Block;

    // A collectable item backed by a world block. Rendering reuses the block's
    // model and block texture array; no item texture cache is involved.
    class BlockItem final : public Item {
    public:
        BlockItem(const std::string& name, const Block& block)
            : Item(name), block_(block) {}

        const Block& getBlock() const;

    private:
        const Block& block_;
    };

} // namespace kc::engine
