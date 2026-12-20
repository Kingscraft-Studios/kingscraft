#pragma once

#include "engine/Event/Events/BlockBreakEvent.hpp"
#include "engine/Event/Events/BlockPlaceEvent.hpp"
#include "engine/Event/Meta/KCEventHandler.hpp"
#include "engine/Event/Listener.hpp"
#include "engine/Event/Meta/EventRegistrar.hpp"

namespace kc::engine {

    // Owns the player's block-interaction rules. The screen only raycasts and
    // fires the request events; this listener validates (range implied by the
    // raycast, world bounds, air, player-AABB overlap) and applies the edit.
    class PlayerBlockInteractionListener : public Listener {
    public:
        // Must be public: EventManager's generated dispatch lambda calls the
        // kcOnEvent helper from outside the class.
        KC_EVENT_HANDLER(BlockBreakEvent, onBlockBreak, ThreadName::GameLogic)
        KC_EVENT_HANDLER(BlockPlaceEvent, onBlockPlace, ThreadName::GameLogic)

    private:
        void onBlockBreak(BlockBreakEvent& event);
        void onBlockPlace(BlockPlaceEvent& event);
    };

}