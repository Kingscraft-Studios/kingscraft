#pragma once
#include "engine/Event/Events/Event.hpp"

namespace kc::engine {

    class CancellableEvent : public Event {
    public:
        virtual ~CancellableEvent() = default;

        bool isCancelled() const noexcept { return cancelled; }
        void setCancelled(bool shouldCancelled) noexcept { cancelled = shouldCancelled; }

    private:
        bool cancelled = false;
    };
}
