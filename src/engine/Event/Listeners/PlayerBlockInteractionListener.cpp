#include "engine/Event/Listeners/PlayerBlockInteractionListener.hpp"

#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/Items/Items.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/World/Physics/CollisionSystem.hpp"
#include "engine/Core/World/World.hpp"
#include "engine/Core/Threading/Threads/Kingscraft.hpp"

namespace kc::engine {

    void PlayerBlockInteractionListener::onBlockBreak(BlockBreakEvent& event) {
        World* world = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!world) return;

        Inventory& inventory = world->getPlayer().getInventory();

        const Block* broken = world->getBlock(event.getX(), event.getY(), event.getZ());
        const Item* item = broken ? Items::findFromBlock(*broken) : nullptr;

        // No item entities exist yet: a collected block item goes straight
        // into Inventory. A full inventory does not prevent the break.
        world->setBlock(event.getX(), event.getY(), event.getZ(), Blocks::AIR);
        world->remeshDirtyChunks();

        if (item) inventory.add(*item, 1);
    }

    void PlayerBlockInteractionListener::onBlockPlace(BlockPlaceEvent& event) {
        World* world = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!world) return;

        Inventory& inventory = world->getPlayer().getInventory();

        const int x = event.getX();
        const int y = event.getY();
        const int z = event.getZ();
        if (y < world->getMinY() || y > world->getMaxY()) return;

        const Block* block = event.getBlock();
        if (!block) return;
        if (block == Blocks::AIR) return;

        if (world->getPlayer().getBodyAABB().overlaps(
                CollisionSystem::blockAABBAt(*block, x, y, z))) {
            return;
        }

        if (!world->setBlock(x, y, z, *block)) return;
        world->remeshDirtyChunks();

        // Consume only after the placement was accepted and applied.
        inventory.consumeSelected(1);
    }

} // namespace kc::engine
