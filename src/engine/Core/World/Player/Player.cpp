#include "engine/Core/World/Player/Player.hpp"
#include "engine/Input/Keys.hpp"
#include "engine/Core/World/Physics/CollisionSystem.hpp"
#include "engine/Core/World/World.hpp"
#include "engine/Event/Core/EventManager.hpp"
#include "engine/Event/Events/PlayerDeathEvent.hpp"
#include "engine/Event/Events/PlayerRespawnEvent.hpp"
#include "engine/Input/InputSystem.hpp"
#include "engine/Core/Threading/Threads/InputThread.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"
#include "engine/Renderer/Frame/GLFWWindow.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
#include "engine/Util/TimeUtil.hpp"
#include "engine/Core/Threading/Runtime.hpp"

namespace kc::engine {

    namespace {
        constexpr float VOID_KILL_Y = -128.0f;

        // How long the player must be unable to make any progress before the
        // watchdog tries to lift them out. Long enough that a normal pause never
        // trips it, short enough that being wedged is not a long wait.
        constexpr float stuckSeconds = 1.5f;

        // Converts a block coordinate into the MIN corner of a body of the given
        // width centred on that block.
        //
        // state_.bodyPos is an AABB min corner, not a center: tick() rebuilds the
        // box with AABB::fromPosition(state_.bodyPos, size) and reads it back out as
        // box.min. Putting it at block + 0.5 therefore straddles the block
        // boundary instead of sitting on it -- a 0.6-wide player spans
        // [x + 0.5, x + 1.1] and overlaps two columns at once. Standing like that,
        // any neighbour a single block higher or lower makes the player embedded
        // or half over a drop, and depenetration then shoves them around the
        // moment they move.
        float centeredMin(int blockCoord, float width) {
            return static_cast<float>(blockCoord) + (1.0f - width) * 0.5f;
        }
    }

    void Player::syncCameraFromState() {
        camera_.setPosition(state_.bodyPos + glm::vec3(Attributes::PLAYER_WIDTH * 0.5f,
                                                       Attributes::EYE_HEIGHT,
                                                       Attributes::PLAYER_WIDTH * 0.5f));
        camera_.setRotation(state_.yaw, state_.pitch);
    }

    void Player::syncStateFromCamera() {
        state_.yaw = camera_.getYaw();
        state_.pitch = camera_.getPitch();
    }

    void Player::placeOnSurface(World& world, int x, int surface, int z) {
        const float y = static_cast<float>(
            std::clamp(surface, world.getMinY(), world.getMaxY())) + 1.0f;
        state_.bodyPos = glm::vec3(centeredMin(x, Attributes::PLAYER_WIDTH), y,
                                   centeredMin(z, Attributes::PLAYER_WIDTH));
        // Any fall velocity carried over from the wait would be applied on the
        // same tick and shove the player straight back down.
        state_.velocityY = 0.0f;
        jumpedThisAirTime_ = false;
        state_.spawnPending = false;
        stuckSeconds_ = 0.0f;
        syncCameraFromState();
    }

    // True when the player has a real, loaded, solid floor to stand on.
    //
    // The spawn sweep already picked a column whose chunk was loaded, but that
    // says nothing about the blocks actually sitting under the player's feet:
    // World::getBlock answers air (0) for any chunk that has not streamed in, so
    // a spawn chosen from a heightmap can still land on nothing. Gravity is
    // applied before tick() runs, so releasing the spawn over empty space drops
    // the player straight through the world and into a sealed pocket inside the
    // terrain, where there is no collision to push them out.
    //
    // Every corner of the footprint is checked, not just the centre, because the
    // player is 0.6 blocks wide and a floor that exists only under half of them
    // tips them into the gap as soon as they move.
    bool Player::hasSolidFloor(const World& world) const {
        const AABB box = AABB::fromPosition(
            state_.bodyPos, glm::vec3(Attributes::PLAYER_WIDTH, Attributes::PLAYER_HEIGHT,
                                      Attributes::PLAYER_WIDTH));

        int x0 = static_cast<int>(std::floor(box.min.x));
        int x1 = static_cast<int>(std::floor(box.max.x - 1.0e-4f));
        int z0 = static_cast<int>(std::floor(box.min.z));
        int z1 = static_cast<int>(std::floor(box.max.z - 1.0e-4f));
        const int feetY = static_cast<int>(std::floor(box.min.y)) - 1;

        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                if (!CollisionSystem::isSolidBlock(world, x, feetY, z)) return false;
            }
        }
        return true;
    }

    // Last-resort rescue for a player the collision pass could not free.
    //
    // CollisionSystem::moveEntity can report failure (wedged with no free cell
    // above and every horizontal escape blocked), and a player can also come to
    // rest inside a sealed air pocket under the terrain where there is simply no
    // collision to resolve against. Both used to end in silence: the player was
    // frozen in place with no way out and nothing in the log.
    //
    // The recovery is deliberately conservative -- walk straight up and take the
    // first spot that fits the body AND has solid ground under it. It never picks
    // a position the player could not have reached, so it cannot drop them out of
    // the world; if nothing qualifies the player is left alone to try again next
    // tick, which happens naturally while the chunks are still streaming in.
    bool Player::recoverFromStuck(World& world) {
        const glm::vec3 size(Attributes::PLAYER_WIDTH, Attributes::PLAYER_HEIGHT,
                             Attributes::PLAYER_WIDTH);
        const glm::vec3 start = state_.bodyPos;

        int from = static_cast<int>(std::floor(start.y)) + 1;
        for (int y = from; y < world.getMaxY() - 1; ++y) {
            glm::vec3 cand = start;
            cand.y = static_cast<float>(y);
            state_.bodyPos = cand;
            if (CollisionSystem::aabbCollides(world, AABB::fromPosition(cand, size))) continue;
            if (!hasSolidFloor(world)) continue;

            state_.velocityY = 0.0f;
            jumpedThisAirTime_ = false;
            stuckSeconds_ = 0.0f;
            syncCameraFromState();
            LogUtils::warn(ThreadName::GameLogic,
                "Player", StringUtils::build("Recovered from being stuck, lifted to y={}", y));
            return true;
        }

        state_.bodyPos = start;
        return false;
    }

    Player::Player(World& world, InputSystem& input, ActionRouter& actions)
        : world_(world), interactionManager_(*this, world), input_(input), actions_(actions) {}

    void Player::init() {
        inventory_.resetDefaults();

        resetMouse();
        lastCursorGeneration_ = input_.getCursorState().generation;
        state_.bodyPos = state_.spawnPos;
        state_.velocityY = 0.0f;
        spawnFinder_.reset();

        state_.yaw = 0.0f;
        state_.pitch = -35.0f;
        syncCameraFromState();

        // Movement state is read from InputSystem on GameLogic; jump taps also
        // arrive as events so the double-tap fly toggle keeps its timing.
        moveContext_ = actions_.addContext(ContextSpec{
            .name = "player-movement",
            .priority = 20,
            .bindings = {
                {{Keys::W}, Action::MoveForward},
                {{Keys::S}, Action::MoveBackward},
                {{Keys::A}, Action::MoveLeft},
                {{Keys::D}, Action::MoveRight},
                {{Keys::SPACE}, Action::Jump},
                {{Keys::LEFT_SHIFT}, Action::FlyDown},
                {{Keys::RIGHT_SHIFT}, Action::FlyDown},
            },
        });

        jumpSub_ = actions_.subscribe(Action::Jump, [this](const ActionEvent& event) {
            if (event.phase != Phase::Pressed) return;
            if (!isCursorCaptured()) return;
            jumpPresses_.push_back(event.time);
        });
    }

    void Player::beginNewWorld(ITerrainGenerator& generator, const WorldMetadata& metadata) {
        spawnFinder_.reset();

        // Seed the spawn from metadata first. If the scan finds nothing, this is
        // the position that is kept (and persisted), so it must be the same
        // sensible default a loaded world would use -- not this player's older
        // hardcoded member default.
        state_.spawnPos = metadata.spawnPos;

        constexpr int spawnSearchRadius = 1536;
        const int originX = static_cast<int>(std::floor(metadata.spawnPos.x));
        const int originZ = static_cast<int>(std::floor(metadata.spawnPos.z));

        if (const auto column = spawnFinder_.findInitial(
                generator, originX, originZ, spawnSearchRadius)) {
            // surfaceY is the top solid block; the body starts one block above it.
            state_.spawnPos = glm::vec3(
                centeredMin(column->location.x, Attributes::PLAYER_WIDTH),
                static_cast<float>(column->location.y) + 1.0f,
                centeredMin(column->location.z, Attributes::PLAYER_WIDTH));

        } else {
            LogUtils::warn(ThreadName::GameLogic, "World", StringUtils::build(
                "No dry land found within {} blocks; keeping configured spawn",
                spawnSearchRadius));
        }

        // A new world always confirms the spawn against the streamed chunks.
        restore(state_.spawnPos, metadata.yaw, metadata.pitch, true);
    }

    void Player::tick(double dt) {
        if (!Runtime::get().inputThread->isInitialized()) return;
        if (state_.dead) return;

        const CursorState cursor = input_.getCursorState();
        if (!isGameplayCursor(cursor.type)) return;
        // GLFW applies the cursor mode asynchronously on InputThread; resync
        // the mouse baseline on each new generation so the camera never jumps.
        if (cursor.generation != lastCursorGeneration_) {
            lastCursorGeneration_ = cursor.generation;
            resetMouse();
        }

        if (state_.spawnPending) {
            // Deliberately does nothing until it can place the player on dry
            // land: committing to a half-streamed world is what used to drop the
            // player onto an ocean floor.
            const SpawnFinder::Result found = spawnFinder_.poll(
                world_,
                static_cast<int>(std::floor(state_.spawnPos.x)),
                static_cast<int>(std::floor(state_.spawnPos.z)));

            if (found.status == SpawnFinder::Status::Placed) {
                // The finder only picks where on the ground plane the spawn
                // belongs; spawnPos keeps its Y and placeOnSurface resolves the
                // body height from the column it reported.
                state_.spawnPos = glm::vec3(centeredMin(found.column.location.x, Attributes::PLAYER_WIDTH),
                                            state_.spawnPos.y,
                                            centeredMin(found.column.location.z, Attributes::PLAYER_WIDTH));
                placeOnSurface(world_, found.column.location.x, found.column.location.y,
                               found.column.location.z);
            }

            // A candidate column is not the same as a floor. Hold here until the
            // blocks under the player's feet are actually solid in the world,
            // otherwise the first tick of movement starts with nothing to stand
            // on and the player falls through the terrain.
            if (!state_.spawnPending && !hasSolidFloor(world_)) {
                state_.spawnPending = true;
                spawnFinder_.reset();
            }

            // Still searching, so hold the player in place. Letting gravity run
            // here is what sank them to the seabed in the first place: the sweep
            // needs a moment to walk outward, and the player was already falling
            // through non-collidable water while it did.
            if (state_.spawnPending) {
                state_.velocityY = 0.0f;
                syncCameraFromState();
                return;
            }
        }

        const float dtf = static_cast<float>(dt);
        const glm::vec3 forward = camera_.getForward();
        const glm::vec3 forwardH = glm::normalize(glm::vec3(forward.x, 0.0f, forward.z));
        const glm::vec3 rightH = glm::normalize(glm::cross(forwardH, glm::vec3(0.0f, 1.0f, 0.0f)));

        glm::vec3 velocity(0.0f);
        AABB box = AABB::fromPosition(state_.bodyPos,
            glm::vec3(Attributes::PLAYER_WIDTH, Attributes::PLAYER_HEIGHT, Attributes::PLAYER_WIDTH));
        if (state_.respawnGrace > 0.0f) {
            state_.respawnGrace -= dtf;
            jumpPresses_.clear();
        } else if (state_.flying) {
            // Consume the press log: a double-tap mid-air restores gravity.
            for (double ts : jumpPresses_) {
                if (ts - lastFlyTap_ < FLY_TOGGLE_WINDOW) {
                    // setFlying() clears jumpPresses_ — stop iterating right away.
                    setFlying(false);
                    break;
                }
                lastFlyTap_ = ts;
            }
            jumpPresses_.clear();

            // Gravity is suppressed by World.cpp while flying; pilot vertical.
            if (input_.isActionDown(Action::MoveForward)) velocity += forwardH * Attributes::FLY_SPEED;
            if (input_.isActionDown(Action::MoveBackward)) velocity -= forwardH * Attributes::FLY_SPEED;
            if (input_.isActionDown(Action::MoveLeft)) velocity -= rightH * Attributes::FLY_SPEED;
            if (input_.isActionDown(Action::MoveRight)) velocity += rightH * Attributes::FLY_SPEED;
            if (input_.isActionDown(Action::Jump)) {
                state_.velocityY = Attributes::FLY_CLIMB_SPEED;
            } else if (input_.isActionDown(Action::FlyDown)) {
                state_.velocityY = -Attributes::FLY_DESCEND_SPEED;
            } else {
                state_.velocityY = 0.0f;
            }
        } else {
            if (input_.isActionDown(Action::MoveForward)) velocity += forwardH * Attributes::WALK_SPEED;
            if (input_.isActionDown(Action::MoveBackward)) velocity -= forwardH * Attributes::WALK_SPEED;
            if (input_.isActionDown(Action::MoveLeft)) velocity -= rightH * Attributes::WALK_SPEED;
            if (input_.isActionDown(Action::MoveRight)) velocity += rightH * Attributes::WALK_SPEED;

            bool grounded = CollisionSystem::aabbCollides(world_, box.translate(glm::vec3(0.0f, -0.05f, 0.0f)));
            if (grounded) {
                state_.velocityY = 0.0f;
                jumpedThisAirTime_ = false;
                if (!jumpPresses_.empty()) {
                    state_.velocityY = Attributes::JUMP_STRENGTH;
                    jumpedThisAirTime_ = true;
                }
            } else if (!jumpPresses_.empty() && jumpedThisAirTime_) {
                // DOUBLE JUMP: in the air after a real jump -> fly mode ON.
                setFlying(true);
            }
            jumpPresses_.clear();
        }
        velocity.y = state_.velocityY;

        const bool freed = CollisionSystem::moveEntity(world_, box, velocity, dtf);
        state_.velocityY = velocity.y;
        state_.bodyPos = box.min;

        // Stuck watchdog.
        //
        // Two separate failure modes have to be caught, and neither shows up as
        // "the player moved somewhere wrong":
        //
        //  1. moveEntity could not free the box. That is a hard signal -- the body
        //     is still inside solid ground.
        //  2. The body is resting but its own box overlaps solid, which means the
        //     depenetration pass gave up (its iteration budget ran out).
        //
        // A third case is a sealed air pocket under the terrain: no collision at
        // all, gravity zeroed by the floor each tick, and the player cannot get
        // out. That one is caught by watching for a stationary body that is not
        // grounded and not falling -- standing still on flat ground is grounded,
        // and a real fall keeps velocityY negative, so neither trips the timer.
        //
        // Flying is exempt throughout: the player is meant to hold a fixed
        // position there.
        const glm::vec3 bodySize(Attributes::PLAYER_WIDTH, Attributes::PLAYER_HEIGHT,
                                 Attributes::PLAYER_WIDTH);
        const bool embedded =
            CollisionSystem::aabbCollides(world_, AABB::fromPosition(state_.bodyPos, bodySize));
        const bool grounded =
            CollisionSystem::aabbCollides(world_, AABB::fromPosition(state_.bodyPos, bodySize)
                                                              .translate(glm::vec3(0.0f, -0.05f, 0.0f)));
        const bool stationary = state_.bodyPos == lastBodyPos_;
        const bool hanging = stationary && state_.velocityY == 0.0f && !grounded;

        if (!state_.flying && ( !freed || embedded || hanging)) {
            stuckSeconds_ += dtf;
            if (stuckSeconds_ >= stuckSeconds && !stuckLogged_) {
                stuckLogged_ = true;
                LogUtils::warn(ThreadName::GameLogic,
                    "Player", StringUtils::build(
                        "Unable to move for {}s (freed={}, embedded={})",
                        static_cast<int>(stuckSeconds), freed ? "yes" : "no",
                        embedded ? "yes" : "no"));
            }
            if (stuckSeconds_ >= stuckSeconds) recoverFromStuck(world_);
        } else {
            stuckSeconds_ = 0.0f;
            stuckLogged_ = false;
        }
        lastBodyPos_ = state_.bodyPos;

        if (state_.bodyPos.y < VOID_KILL_Y) {
            state_.dead = true;
            setFlying(false);
            EventManager::get().callEvent<PlayerDeathEvent>(DeathCause::Void);
            return;
        }

        syncCameraFromState();

        double mx = Runtime::get().inputThread->getLastX();
        double my = Runtime::get().inputThread->getLastY();
        double dx = mx - lastMouseX_;
        double dy = lastMouseY_ - my;
        lastMouseX_ = mx;
        lastMouseY_ = my;

        if (dx != 0.0 || dy != 0.0) {
            camera_.rotate(static_cast<float>(dx) * 0.1f, static_cast<float>(dy) * 0.1f);
            syncStateFromCamera();
        }
    }

    void Player::setSpawn(const glm::vec3& spawn) {
        state_.spawnPos = spawn;
        // A new spawn point invalidates whatever the previous sweep had found.
        spawnFinder_.reset();
    }

    void Player::restore(const glm::vec3& position, float yaw, float pitch, bool snapToSurface) {
        state_.bodyPos = position;
        state_.yaw = yaw;
        state_.pitch = pitch;
        syncCameraFromState();
        // Only a fresh default spawn needs the surface snap; a persisted
        // position keeps its exact Y (e.g. inside a dug-out room / box).
        state_.spawnPending = snapToSurface;
        if (snapToSurface) spawnFinder_.reset();
        setFlying(false);
    }

    void Player::applyState(const PlayerState& state) {
        state_ = state;
        syncCameraFromState();
    }

    void Player::respawn() {
        state_.bodyPos = state_.spawnPos;
        state_.velocityY = 0.0f;
        state_.respawnGrace = 0.4f;
        state_.spawnPending = true;
        // A respawn is a fresh spawn request: never resume a half-finished sweep.
        spawnFinder_.reset();
        state_.dead = false;
        setFlying(false);
        EventManager::get().callEvent<PlayerRespawnEvent>();
    }

    void Player::updateProjection(VkExtent2D extent, float fov, float nearPlane, float farPlane) {
        float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
        camera_.setAspectRatio(aspect);
        camera_.setFov(fov);
        camera_.setNearPlane(nearPlane);
        camera_.setFarPlane(farPlane);
    }

    void Player::setFlying(bool flying) {
        state_.flying = flying;
        jumpedThisAirTime_ = false;
        jumpPresses_.clear();
        lastFlyTap_ = -1.0e9;
        state_.velocityY = flying ? Attributes::FLY_CLIMB_SPEED : 0.0f;
    }

    bool Player::isCursorCaptured() const {
        return isGameplayCursor(input_.getCursorState().type);
    }

    void Player::onCursorTypeChanged(CursorType type) {
        // Resync on both edges of the transition: GLFW may report a new cursor
        // position between this event and InputThread applying the new mode.
        resetMouse();
        lastCursorGeneration_ = input_.getCursorState().generation;
        if (isGameplayCursor(type)) {
            syncCameraFromState();
        } else {
            jumpPresses_.clear();
        }
    }

    void Player::resetMouse() {
        if (Runtime::get().inputThread->isInitialized()) {
            lastMouseX_ = Runtime::get().inputThread->getLastX();
            lastMouseY_ = Runtime::get().inputThread->getLastY();
        }
    }

    glm::mat4 Player::getViewProj() const {
        return camera_.getProjectionMatrix() * camera_.getViewMatrix();
    }

} // namespace kc::engine
