#pragma once
#include "../Event.hpp"

namespace kc::engine {

    // Fired after registries have been built.
    // Plug point for mods/misc code to register or hook registry-related content via listeners.
    class RegistryBuildEvent : public Event {
    public:
    };
}
