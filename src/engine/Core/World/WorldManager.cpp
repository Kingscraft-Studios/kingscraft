#include "engine/Core/World/WorldManager.hpp"

#include <exception>
#include <string>
#include <utility>

#include "engine/Bus/MessageBus.hpp"
#include "engine/IO/Templates/WorldMetadataTemplate.hpp"
#include "engine/Core/Threading/Threads/IO.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

namespace kc::engine {
    WorldManager::~WorldManager() {
        destroyWorld();
    }

    bool WorldManager::createWorld(CreateCallback callback) {
        if (world || creating) {
            LogUtils::warn(ThreadName::GameLogic, "World", "World already exists or creation is in progress");
            return false;
        }

        creating = true;

        auto handle = MessageBus::Get().request<WorldMetadataTemplate::LoadOutcome>(ThreadName::Engine, []() {
            return IO::Get().getBuiltinTemplates().getWorldMetadataTemplate().load();
        });

        if (!handle.enqueued()) {
            // The Engine never accepted the request, so no result will ever
            // arrive. Clear the flag and let the caller retry.
            creating = false;
            LogUtils::warn(ThreadName::GameLogic,
                "World", "Metadata request could not be enqueued; creation aborted");
            if (callback) callback(false);
            return false;
        }

        // The continuation is posted to GameLogic, the thread that owns and
        // destroys this manager. Cancelling pendingMetadata_ retracts it, so
        // the callback cannot outlive `this`.
        handle.then_on(ThreadName::GameLogic, [this, callback] (WorldMetadataTemplate::LoadOutcome outcome) mutable {

            pendingMetadata_.cancel();
            creating = false;

            bool success = false;

            if (outcome.result == WorldMetadataTemplate::LoadResult::Invalid) {
                LogUtils::error(ThreadName::GameLogic, "World",
                    "World metadata is invalid or incompatible; world creation aborted");
                if (callback) callback(false);
                return;
            }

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
        }, [this, callback](RequestStatus status, const std::string& reason) mutable {
            pendingMetadata_.cancel();
            creating = false;

            LogUtils::error(ThreadName::GameLogic, "World", StringUtils::build(
                "Metadata request failed (status {}): {}", static_cast<int>(status), reason));

            if (callback) callback(false);
        });

        pendingMetadata_ = std::move(handle);
        return true;
    }

    void WorldManager::destroyWorld() {
        // Cancels the request and retracts any already-posted continuation.
        creating = false;
        pendingMetadata_.cancel();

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
