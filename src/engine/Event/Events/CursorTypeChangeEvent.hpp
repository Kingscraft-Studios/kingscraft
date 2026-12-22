#pragma once

#include "engine/Event/Event.hpp"
#include "engine/Input/CursorType.hpp"

namespace kc::engine {

    // Fired on GameLogic whenever Kingscraft::setCursorType changes the
    // authoritative cursor type. WorldScreen listens to sync Player/Camera.
    class CursorTypeChangeEvent : public Event {
    public:
        CursorTypeChangeEvent(CursorType type, CursorType previous)
            : type_(type), previous_(previous) {}

        CursorType getType() const { return type_; }
        CursorType getPrevious() const { return previous_; }

    private:
        CursorType type_ = CursorType::Disabled;
        CursorType previous_ = CursorType::Disabled;
    };

} // namespace kc::engine
