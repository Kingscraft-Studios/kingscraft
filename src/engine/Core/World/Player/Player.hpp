#pragma once

#include "engine/Core/Math/Camera.hpp"
#include "engine/Core/World/Physics/AABB.hpp"
#include "engine/Core/World/Player/Inventory.hpp"
#include "engine/Core/World/Player/PlayerInteractionManager.hpp"
#include "engine/Core/World/Player/PlayerState.hpp"
#include "engine/Core/World/Player/SpawnFinder.hpp"
#include "engine/Input/ActionRouter.hpp"
#include "engine/Input/CursorType.hpp"
#include <vulkan/vulkan.h>

#include "engine/Core/Config/Attributes.hpp"

#include <vector>

namespace kc::engine {

    class InputSystem;
    class GLFWWindow;
    class World;
    class ITerrainGenerator;
    struct WorldMetadata;

    // The local player: owns its camera, logical state, player input bindings
    // and the movement/interaction behaviour that goes with them.
    //
    // Item ownership is one step deeper: Player owns one Inventory, and that
    // Inventory owns the Hotbar. Player never owns a Hotbar directly.
    //
    // Deliberately not part of an Entity roster yet -- there is no Entity
    // system in the engine. World owns exactly one Player as a direct member.
    class Player {
    public:

        // World, input and action routing are lifetime-stable dependencies: a
        // player belongs to exactly one of each, so they are injected once
        // instead of being passed through tick() or a late init().
        // InputSystem and ActionRouter remain engine-owned; Player owns only
        // the contexts/subscriptions it creates from them.
        Player(World& world, InputSystem& input, ActionRouter& actions);

        // Runtime reset and event wiring. The dependencies above are already
        // stored; call after World's constructor body has finished its setup.
        void init();

        // New-world spawn: runs the generator-backed search, then leaves the
        // streaming spawn sweep pending so tick() confirms the floor is loaded.
        void beginNewWorld(ITerrainGenerator& generator, const WorldMetadata& metadata);

        void tick(double dt);
        void updateProjection(VkExtent2D extent, float fov, float nearPlane, float farPlane);

        Camera& getCamera() { return camera_; }
        glm::mat4 getViewProj() const;

        const PlayerState& getState() const { return state_; }
        // Restores a snapshot (position + facing) and re-syncs the camera.
        void applyState(const PlayerState& state);

        // Player owns Inventory; Inventory owns Hotbar. Callers reach the
        // hotbar through Inventory rather than through a Player member.
        Inventory& getInventory() { return inventory_; }
        PlayerInteractionManager& getInteractionManager() { return interactionManager_; }

        // Derived from the authoritative CursorState published by InputThread.
        bool isCursorCaptured() const;
        // Called on GameLogic from WorldScreen's CursorTypeChangeEvent handler.
        void onCursorTypeChanged(CursorType type);

        glm::vec3 getBodyPosition() const { return state_.bodyPos; }
        float getVelocityY() const { return state_.velocityY; }
        void setVelocityY(float v) { state_.velocityY = v; }
        // Double-jump fly mode: gravity is suppressed (World.cpp) and vertical
        // movement is driven by SPACE (climb) / Shift (descend). Double-jumping
        // toggles it on/off through setFlying(). Runtime-only, reset on
        // respawn/load.
        bool isFlying() const { return state_.flying; }
        void setFlying(bool flying);
        glm::vec3 getSpawn() const { return state_.spawnPos; }
        // Changes the respawn point without moving the player.
        void setSpawn(const glm::vec3& spawn);
        // Restores a saved player state (position + facing) on world load.
        void restore(const glm::vec3& position, float yaw, float pitch, bool snapToSurface = false);
        bool isDead() const { return state_.dead; }
        void respawn();
        AABB getBodyAABB() const {
            return AABB::fromPosition(state_.bodyPos,
                glm::vec3(Attributes::PLAYER_WIDTH, Attributes::PLAYER_HEIGHT, Attributes::PLAYER_WIDTH));
        }

    private:
        // Camera is a derived view of state_; every write goes through these.
        void syncCameraFromState();
        void syncStateFromCamera();
        void resetMouse();

        void placeOnSurface(World& world, int x, int surface, int z);

        // True when every block under the player's footprint is loaded and solid.
        bool hasSolidFloor(const World& world) const;

        // Last-resort rescue for a player the collision pass could not free: lifts
        // them to the first position above where they are stuck that both fits
        // their body and has a floor under it. Returns false when no such
        // position exists, which means the surrounding chunks are not in yet.
        bool recoverFromStuck(World& world);

        PlayerState state_;
        Camera camera_;
        Inventory inventory_;
        World& world_;
        PlayerInteractionManager interactionManager_;
        InputSystem& input_;
        ActionRouter& actions_;
        ContextHandle moveContext_;
        ActionRouter::Subscription jumpSub_;
        double lastMouseX_ = 0.0;
        double lastMouseY_ = 0.0;
        uint32_t lastCursorGeneration_ = 0;
        // Owns the resumable terrain sweep that decides where a pending spawn
        // lands. Reset whenever a new spawn request starts, so it never carries
        // a half-finished sweep from a previous position.
        SpawnFinder spawnFinder_;

        // Watchdog for the player being wedged with no way out. `stuckSeconds_`
        // counts consecutive stationary frames that also fail a "could I move?"
        // test, so standing still on flat ground never accumulates; only being
        // unable to make progress does. See tick() for exactly what counts.
        glm::vec3 lastBodyPos_{0.0f};
        float stuckSeconds_ = 0.0f;
        bool stuckLogged_ = false;

        // Fly mode (double-jump toggles gravity off, SPACE/Shift pilot vertically).
        static constexpr double FLY_TOGGLE_WINDOW = 0.35;   // seconds between taps
        std::vector<double> jumpPresses_;
        double lastFlyTap_ = -1.0e9;
        bool jumpedThisAirTime_ = false;
    };

} // namespace kc::engine
