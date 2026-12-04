#pragma once
#include "engine/Event/Events/Event.hpp"

namespace kc::engine {

    // Fired when the player is returned to life (respawn button). Listeners
    // undo whatever PlayerDeathEvent did (re-capture cursor, hide overlay).
    class PlayerRespawnEvent : public Event {
    public:
    };
}