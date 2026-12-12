#include "engine/Listener/RenderRegistryReloadListener.hpp"

#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Threads/RenderThread.hpp"

namespace kc::engine {

    void RenderRegistryReloadListener::onRegistryReload(RegistryReloadEvent&) {
        // Routed to the Renderer thread by the dispatcher: rebuild the renderer
        // resources from the reloaded registry between frames, directly. No
        // MessageBus hop needed — this body already runs on the renderer.
        Runtime::get().renderThread->reloadRegistryResources();
    }

}