#pragma once

#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/World/Chunk/Location.hpp"
#include "../Event.hpp"

namespace kc::engine {

    // Fired after any block mutation has been applied (world cell updated,
    // cache + unsaved-chunk tracking updated). Covers break, place, and every
    // future edit path since World::setBlock is the single mutation point.
    // previous is nullptr when the cell was air.
    class BlockChangedEvent : public Event {
    public:
        enum class Action {
            Place,
            Break,
            Other
        };

        BlockChangedEvent(Location location, const Block* previous,
                          const Block* current)
            : location_(location), previous_(previous),
              current_(current) {}

        BlockChangedEvent(int x, int y, int z, const Block* previous,
                          const Block* current)
            : BlockChangedEvent(Location{x, y, z}, previous, current) {}

        const Location& getLocation() const { return location_; }
        int getX() const { return location_.x; }
        int getY() const { return location_.y; }
        int getZ() const { return location_.z; }
        const Block* getPrevious() const { return previous_; }
        const Block* getCurrent() const { return current_; }
        Action getAction() const {
            const bool previousIsAir = !previous_ || previous_->isAir();
            const bool currentIsAir = !current_ || current_->isAir();
            if (previousIsAir && !currentIsAir) return Action::Place;
            if (!previousIsAir && currentIsAir) return Action::Break;
            return Action::Other;
        }
    private:
        Location location_;
        const Block* previous_ = nullptr;
        const Block* current_ = nullptr;
    };
}
