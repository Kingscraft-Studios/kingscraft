#include "engine/Event/Listeners/PlayerBlockInteractionListener.hpp"

#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/Items/Items.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Screen/WorldScreen.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/World/Physics/CollisionSystem.hpp"
#include "engine/Core/Threading/Threads/Kingscraft.hpp"

namespace kc::engine {

    namespace {
        WorldScreen* currentWorldScreen() {
            return dynamic_cast<WorldScreen*>(
                Runtime::get().kingscraft->getScreenManager().getCurrent());
        }
    }

    void PlayerBlockInteractionListener::onBlockBreak(BlockBreakEvent& event) {
        World* world = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!world) return;

        const uint64_t encoded = world->getBlock(event.getX(), event.getY(), event.getZ());
        const Block* broken = Registry<Block>::getRegistry().get(encoded);
        const Item* dropped = broken ? Items::findForBlock(*broken) : nullptr;
        WorldScreen* screen = currentWorldScreen();

        // Refuse the break rather than destroy an item we cannot store.
        if (dropped && screen && !screen->canAcceptItem(*dropped)) return;

        world->setBlock(event.getX(), event.getY(), event.getZ(), Blocks::AIR);
        world->remeshDirtyChunks();

        if (dropped && screen) screen->addItemToHotbar(*dropped, 1);
    }

    void PlayerBlockInteractionListener::onBlockPlace(BlockPlaceEvent& event) {
        World* world = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!world) return;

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

        world->setBlock(x, y, z, *block);
        world->remeshDirtyChunks();

        // Consume only after the placement was accepted and applied.
        if (WorldScreen* screen = currentWorldScreen()) {
            screen->consumeSelectedItem(1);
        }
    }

} // namespace kc::engine
