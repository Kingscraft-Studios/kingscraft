#pragma once

#include "engine/Event/Events/Event.hpp"

namespace kc::engine {

    class Block;

    // Fired after any block mutation has been applied (world cell updated,
    // cache + unsaved-chunk tracking updated). Covers break, place, and every
    // future edit path since World::setBlock is the single mutation point.
    // previous is nullptr when the cell was air.
    class BlockChangedEvent : public Event {
    public:
        BlockChangedEvent(int x, int y, int z, const Block* previous,
                          const Block* current)
            : x_(x), y_(y), z_(z), previous_(previous),
              current_(current) {}

        int getX() const { return x_; }
        int getY() const { return y_; }
        int getZ() const { return z_; }
        const Block* getPrevious() const { return previous_; }
        const Block* getCurrent() const { return current_; }
    private:
        int x_ = 0, y_ = 0, z_ = 0;
        const Block* previous_ = nullptr;
        const Block* current_ = nullptr;
    };
}
