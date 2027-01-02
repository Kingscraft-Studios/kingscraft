#include "engine/Core/World/Player/PlayerInteractionManager.hpp"

#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/Items/BlockItem.hpp"
#include "engine/Core/Items/Items.hpp"
#include "engine/Core/World/Physics/CollisionSystem.hpp"
#include "engine/Core/World/Player/Player.hpp"
#include "engine/Core/World/World.hpp"
#include "engine/Event/Core/EventManager.hpp"

namespace kc::engine {

    bool PlayerInteractionManager::tryBreakBlock(const Location& location) {
        const Block* broken = world_.getBlock(location.x, location.y, location.z);
        if (!broken || broken == Blocks::AIR) return false;

        const Item* item = Items::findFromBlock(*broken);
        if (!world_.setBlock(location.x, location.y, location.z, Blocks::AIR)) return false;

        world_.remeshDirtyChunks();
        if (item) player_.getInventory().add(*item, 1);
        // TODO: Add Block Break Event
        return true;
    }

    bool PlayerInteractionManager::tryPlaceSelectedBlock(const Location& location) {
        if (location.y < world_.getMinY() || location.y > world_.getMaxY()) return false;

        Inventory& inventory = player_.getInventory();
        const Item* item = inventory.getSelectedItem();
        if (!item || inventory.getSelectedCount() <= 0) return false;

        const auto* blockItem = dynamic_cast<const BlockItem*>(item);
        if (!blockItem) return false;

        const Block& block = blockItem->getBlock();
        if (&block == Blocks::AIR) return false;
        if (player_.getBodyAABB().overlaps(
                CollisionSystem::blockAABBAt(block, location.x, location.y, location.z))) {
            return false;
        }

        if (!world_.setBlock(location.x, location.y, location.z, block)) return false;

        world_.remeshDirtyChunks();
        inventory.consumeSelected(1);
        // TODO: Add Block Place Event
        return true;
    }

} // namespace kc::engine