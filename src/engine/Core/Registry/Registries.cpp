#include "engine/Core/Registry/Registries.hpp"

#include "engine/Core/Registry/RegistryCatalog.hpp"
#include "engine/Core/Threading/WorkerPool.hpp"
#include "engine/Event/EventManager.hpp"
#include "engine/Util/LogUtils.hpp"

#include <chrono>
#include <stdexcept>

#include "engine/Util/StringUtils.hpp"

namespace kc::engine {
    std::atomic<bool> Registries::built_{false};
    std::mutex Registries::mutex_;
    std::condition_variable Registries::cv_;
    std::mutex Registries::buildMutex_;

    void Registries::build() {
        // Serializes direct builds with reloads; buildImpl assumes the lock.
        std::lock_guard<std::mutex> lock(buildMutex_);
        buildImpl();
    }

    void Registries::buildImpl() {
        // A rebuild must not let readers observe the new generation as ready
        // until every payload finalizer has run.
        built_.store(false);

        addAllRegistry();

        {
            std::lock_guard<std::mutex> lock(mutex_);
            built_.store(true);
        }
        cv_.notify_all();
    }

    std::shared_future<void> Registries::reload() {
        return WorkerPool::get().startWorker([]() {
            // Serializes overlapping reloads: both gens mutate the same
            // singleton registries, so two builds must never interleave.
            std::lock_guard<std::mutex> lock(buildMutex_);

            // Close the barrier before clearing: otherwise waitForBuild() could
            // still observe the previous generation as ready during the clear.
            built_.store(false);

            const auto started = std::chrono::steady_clock::now();
            LogUtils::info(ThreadName::Worker, "Registry", "Registry reload starting...");

            try {
                clearAllRegistry();

                buildImpl();

                EventManager::get().callEvent<RegistryReloadEvent>();

                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();

                LogUtils::info(ThreadName::Worker, "Registry", StringUtils::build("Registry reload completed in {}ms.", elapsed));
            } catch (const std::runtime_error& e) {
                LogUtils::error(ThreadName::Worker, "Registry", StringUtils::build("Registry reload failed: {}", e.what()));
            } catch (...) {
                LogUtils::error(ThreadName::Worker, "Registry", "Registry reload failed with an unknown exception.");
            }
        });
    }

    void Registries::addAllRegistry() {
        RegistryCatalog::buildAll();
    }

    void Registries::clearAllRegistry() {
        RegistryCatalog::clearAll();
    }
} // namespace kc::engine