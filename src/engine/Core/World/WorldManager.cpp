#include "engine/Core/World/WorldManager.hpp"

#include <exception>
#include <string>
#include <utility>

#include "engine/Bus/MessageBus.hpp"
#include "engine/IO/Templates/WorldMetadataTemplate.hpp"
#include "engine/Threads/IO.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

namespace kc::engine {
    WorldManager::~WorldManager() {
        destroyWorld();
        lifetimeToken.reset();
    }

    bool WorldManager::createWorld(CreateCallback callback) {
        if (world || creating) {
            LogUtils::warn(ThreadName::GameLogic, "World", "World already exists or creation is in progress");
            return false;
        }

        creating = true;

        const std::uint64_t requestId = ++requestGeneration;
        const std::weak_ptr lifetime = lifetimeToken;

        const bool enqueued = MessageBus::Get().request<WorldMetadataTemplate::LoadOutcome>(ThreadName::Engine, []() {
            return IO::Get().getBuiltinTemplates().getWorldMetadataTemplate().load();
        }, ThreadName::GameLogic, [this, lifetime, requestId, callback] (WorldMetadataTemplate::LoadOutcome outcome) mutable {

            // Manager may have been destroyed while the request was pending.
            if (lifetime.expired())
                return;

            // Ignore canceled or outdated creation requests.
            if (requestId != requestGeneration)
                return;

            creating = false;

            bool success = false;

            try {
                const bool loaded =
                    outcome.result == WorldMetadataTemplate::LoadResult::Ok;

                WorldMetadata metadata = loaded
                    ? std::move(outcome.metadata)
                    : WorldMetadata{};

                const WorldStartMode mode = loaded
                    ? WorldStartMode::Loaded
                    : WorldStartMode::New;

                // Inert until World calls initialize(metadata). A corrupt file
                // starts a new world and is overwritten on the next save.
                auto newTerrainGenerator = std::make_unique<DefaultTerrainGenerator>();

                // Construct the world only after metadata is fully resolved.
                auto newWorld = std::make_unique<World>(*newTerrainGenerator, metadata, mode);

                // Publish ownership only after construction succeeds.
                // World must be destroyed before its generator.
                this->terrainGenerator = std::move(newTerrainGenerator);
                this->world = std::move(newWorld);

                LogUtils::info(ThreadName::GameLogic,"World", "World session created");

                success = true;

            } catch (const std::exception& e) {
                LogUtils::error(ThreadName::GameLogic,"World", StringUtils::build("Failed to create world: {}", e.what()));
            }

            if (callback) {
                callback(success);
            }
        });

        if (!enqueued) {
            // The Engine never accepted the request, so no reply will ever
            // arrive. Clear the flag and let the caller retry.
            creating = false;
            LogUtils::warn(ThreadName::GameLogic,
                "World", "Metadata request could not be enqueued; creation aborted");
            if (callback) callback(false);
            return false;
        }

        return true;
    }

    void WorldManager::destroyWorld() {
        // Invalidates any pending creation callback.
        ++requestGeneration;
        creating = false;

        if (!world) {
            terrainGenerator.reset();
            return;
        }

        // World destructor stops and joins its workers and stages its saves.
        world.reset();

        // World stores a reference to this generator.
        terrainGenerator.reset();

        LogUtils::info(ThreadName::GameLogic, "World", "World session destroyed");
    }
}
