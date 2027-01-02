#pragma once
#include "../Event.hpp"
#include "engine/Core/World/Chunk/Location.hpp"

namespace kc::engine {

    // Fired on the GameLogic thread when a chunk starts unloading (before
    // deferral to the pending-cleanup ring / renderer GPU teardown).
    class ChunkUnloadedEvent : public Event {
    public:
        explicit ChunkUnloadedEvent(Location gridPosition) : gridPosition_(gridPosition) {}
        ChunkUnloadedEvent(int gridX, int gridZ) : gridPosition_(gridX, gridZ) {}
        const Location& getGridPosition() const { return gridPosition_; }
        int getGridX() const { return gridPosition_.x; }
        int getGridZ() const { return gridPosition_.z; }
    private:
        Location gridPosition_;
    };
}