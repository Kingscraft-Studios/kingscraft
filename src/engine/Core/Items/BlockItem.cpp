#include "engine/Core/Items/BlockItem.hpp"

#include "engine/Core/Blocks/Block.hpp"

namespace kc::engine {

    const Block& BlockItem::getBlock() const {
        return block_;
    }

} // namespace kc::engine
