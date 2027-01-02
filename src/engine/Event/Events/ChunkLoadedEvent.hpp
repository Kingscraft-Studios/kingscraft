#pragma once
#include "../Event.hpp"
#include "engine/Core/World/Chunk/Location.hpp"

namespace kc::engine {

    // Fired on the GameLogic thread once a chunk finishes loading and is
    // installed into the live world (async pipeline install, or the initial
    // 3x3 / boundary synchronous load).
    class ChunkLoadedEvent : public Event {
    public:
        explicit ChunkLoadedEvent(Location gridPosition) : gridPosition_(gridPosition) {}
        ChunkLoadedEvent(int gridX, int gridZ) : gridPosition_(gridX, gridZ) {}
        const Location& getGridPosition() const { return gridPosition_; }
        int getGridX() const { return gridPosition_.x; }
        int getGridZ() const { return gridPosition_.z; }
    private:
        Location gridPosition_;
    };
}