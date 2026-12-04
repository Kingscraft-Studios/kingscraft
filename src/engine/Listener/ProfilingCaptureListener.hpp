#pragma once

#include "engine/Event/Events/MetricsUpdateEvent.hpp"
#include "engine/Event/KCEventHandler.hpp"
#include "engine/Event/Listener.hpp"
#include "engine/Event/detail/EventRegistrar.hpp"

namespace kc::engine {

    // Feeds the on-demand profiler capture from the GameLogic thread.
    // Observability fires MetricsUpdateEvent from the engine thread; the
    // dispatcher routes it here, so the capture is fed on the same thread it
    // always was (previously WorldScreen::render).
    class ProfilingCaptureListener : public Listener {
    public:
        // Must be public: EventManager's generated dispatch lambda calls the
        // kcOnEvent helper from outside the class.
        KC_EVENT_HANDLER(MetricsUpdateEvent, onMetricsUpdate, ThreadName::GameLogic)

    private:
        void onMetricsUpdate(MetricsUpdateEvent& event);
    };

}
