#pragma once

#include "engine/Event/Events/PlayerDeathEvent.hpp"
#include "engine/Event/Events/PlayerRespawnEvent.hpp"
#include "engine/Event/KCEventHandler.hpp"
#include "engine/Event/Listener.hpp"
#include "engine/Event/detail/EventRegistrar.hpp"

namespace kc::engine {

    // Drives the death/respawn UI transition: this listener is the GameLogic
    // side of "something happened to the player", while the actual cursor +
    // overlay toggling lives on the WorldScreen (reached via the live screen).
    class PlayerLifecycleListener : public Listener {
    public:
        // Must be public: EventManager's generated dispatch lambda calls the
        // kcOnEvent helper from outside the class.
        KC_EVENT_HANDLER(PlayerDeathEvent, onPlayerDeath, ThreadName::GameLogic)
        KC_EVENT_HANDLER(PlayerRespawnEvent, onPlayerRespawn, ThreadName::GameLogic)

    private:
        void onPlayerDeath(PlayerDeathEvent& event);
        void onPlayerRespawn(PlayerRespawnEvent& event);
    };

}