#pragma once

#include <atomic>
#include <condition_variable>
#include <future>
#include <mutex>

namespace kc::engine {
    class Registries {
    public:
        static void build();
        static bool isBuilt() { return built_.load(); }
        static void waitForBuild()  {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [] { return built_.load(); });
        }

        // Clears + rebuilds the block registry on a WorkerPool worker, then
        // fires RegistryReloadEvent (the point where mods re-register their
        // entries). Listeners bound to other threads (the renderer rebuild, the
        // game-side remesh) are reached through the dispatcher's thread routing.
        // Returns a future completed when the reload finishes. Concurrent
        // reloads serialize on buildMutex_.
        static std::shared_future<void> reload();

    private:
        // Caller must hold buildMutex_.
        static void buildImpl();
        static void addAllRegistry();
        static void clearAllRegistry();

        static std::atomic<bool> built_;
        static std::mutex mutex_;
        static std::condition_variable cv_;
        static std::mutex buildMutex_;
    };
}