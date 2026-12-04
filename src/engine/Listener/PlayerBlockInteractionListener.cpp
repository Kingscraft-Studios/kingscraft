#include "engine/Listener/PlayerBlockInteractionListener.hpp"

#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/Runtime.hpp"
#include "engine/Core/World/Physics/CollisionSystem.hpp"
#include "engine/Threads/Kingscraft.hpp"

namespace kc::engine {

    void PlayerBlockInteractionListener::onBlockBreak(BlockBreakEvent& event) {
        World* world = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!world) return;
        world->setBlock(event.getX(), event.getY(), event.getZ(), Blocks::AIR);
        world->remeshDirtyChunks();
    }

    void PlayerBlockInteractionListener::onBlockPlace(BlockPlaceEvent& event) {
        World* world = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!world) return;

        const int x = event.getX();
        const int y = event.getY();
        const int z = event.getZ();
        if (y < world->getMinY() || y > world->getMaxY()) return;

        const RegistryKey<Block>& key = event.getBlock();
        if (!key) return;
        if (key == Blocks::AIR) return;

        const Block& block = key;
        if (world->getPlayerController().getBodyAABB().overlaps(
                CollisionSystem::blockAABBAt(block, x, y, z))) {
            return;
        }

        world->setBlock(x, y, z, block);
        world->remeshDirtyChunks();
    }

}