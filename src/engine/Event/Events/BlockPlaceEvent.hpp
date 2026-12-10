#pragma once

#include "engine/Event/Events/Event.hpp"

namespace kc::engine {

    class Block;

    // Fired before a player places the hotbar-selected block at (x, y, z).
    // face is the raycast hit face pointing from the hit cell toward the
    // placement cell. replaced is whatever currently occupies the target cell
    // (nullptr when it is air).
    class BlockPlaceEvent : public Event {
    public:
        BlockPlaceEvent(int x, int y, int z, const Block* block,
                        const Block* replaced, int face)
            : x_(x), y_(y), z_(z), block_(block),
              replaced_(replaced), face_(face) {}

        int getX() const { return x_; }
        int getY() const { return y_; }
        int getZ() const { return z_; }
        int getFace() const { return face_; }
        const Block* getBlock() const { return block_; }
        const Block* getReplaced() const { return replaced_; }
    private:
        int x_ = 0, y_ = 0, z_ = 0;
        const Block* block_ = nullptr;
        const Block* replaced_ = nullptr;
        int face_ = 0;
    };
}
