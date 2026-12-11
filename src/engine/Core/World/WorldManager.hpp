#pragma once
#include <functional>
#include <memory>

#include "engine/Bus/RequestHandle.hpp"
#include "engine/Core/World/Generation/Generators/TerrainGenerator.hpp"
#include "engine/Core/World/World.hpp"
#include "engine/IO/Templates/WorldMetadataTemplate.hpp"

namespace kc::engine {

    class WorldManager {
    public:
        using CreateCallback = std::function<void(bool)>;

        WorldManager() = default;
        ~WorldManager();

        WorldManager(const WorldManager&) = delete;
        WorldManager& operator=(const WorldManager&) = delete;

        // Starts asynchronous world creation.
        // Returns false if a world exists or creation is already in progress.
        bool createWorld(CreateCallback callback = {});

        // Cancels pending creation and destroys the active world if any.
        // Must run on GameLogic, or after that thread has been joined.
        void destroyWorld();

        bool hasWorld() const { return static_cast<bool>(world); }
        bool isCreating() const { return creating; }

        // Returns the active world, or nullptr when no world session exists.
        // Callers must null-check; there is intentionally no reference-returning
        // accessor.
        [[nodiscard]] World* getWorld() { return world.get(); }
        [[nodiscard]] const World* getWorld() const { return world.get(); }

        DefaultTerrainGenerator* getTerrainGenerator() {
            return terrainGenerator.get();
        }
    private:
        std::unique_ptr<DefaultTerrainGenerator> terrainGenerator;
        std::unique_ptr<World> world;

        bool creating = false;

        // Keeps the in-flight metadata request alive until it settles. The
        // handle cancels and retracts the continuation when creation is torn
        // down, so it also guarantees the callback cannot outlive this manager.
        RequestHandle<WorldMetadataTemplate::LoadOutcome> pendingMetadata_;
    };
}
