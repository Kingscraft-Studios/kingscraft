#pragma once

#include "engine/Event/Events/RegistryReloadEvent.hpp"
#include "engine/Event/KCEventHandler.hpp"
#include "engine/Event/Listener.hpp"
#include "engine/Event/detail/EventRegistrar.hpp"

namespace kc::engine {

    // Game-side listener: runs on the GameLogic thread at High priority (after
    // the renderer listener has rebuilt block textures at Highest) and updates
    // everything that depends on the new registry (world chunk geometry +
    // hotbar icons).
    class WorldRegistryReloadListener : public Listener {
    public:
        // Must be public: EventManager's generated dispatch lambda calls the
        // kcOnEvent helper from outside the class.
        KC_EVENT_HANDLER(RegistryReloadEvent, onRegistryReload, EventPriority::High, ThreadName::GameLogic)

    private:
        void onRegistryReload(RegistryReloadEvent& event);
    };

}