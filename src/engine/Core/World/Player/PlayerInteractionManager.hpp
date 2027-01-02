#pragma once

#include "engine/Core/World/Chunk/Location.hpp"

namespace kc::engine {

    class Player;
    class World;

    // Applies player block interactions directly to the owning world and
    // inventory. Events remain available for post-change notifications.
    class PlayerInteractionManager {
    public:
        PlayerInteractionManager(Player& player, World& world)
            : player_(player), world_(world) {}

        bool tryBreakBlock(const Location& location);
        bool tryPlaceSelectedBlock(const Location& location);

    private:
        Player& player_;
        World& world_;
    };

} // namespace kc::engine