#include "engine/Listener/WorldRegistryReloadListener.hpp"

#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Screen/WorldScreen.hpp"
#include "engine/Threads/Kingscraft.hpp"

namespace kc::engine {

    void WorldRegistryReloadListener::onRegistryReload(RegistryReloadEvent&) {
        // Routed to the GameLogic thread by the dispatcher, after the renderer
        // listener (Highest priority) finished rebuilding — safe to remesh
        // against the fresh block textures.
        //
        // F10 also works from the main menu, where no world exists yet; the
        // registry rebuild still needs to complete, it just has no chunks.
        World* world = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!world) return;

        world->remeshAllChunks();

        if (auto* worldScreen = dynamic_cast<WorldScreen*>(
                Runtime::get().kingscraft->getScreenManager().getCurrent())) {
            worldScreen->refreshHotbar();
        }
    }

}