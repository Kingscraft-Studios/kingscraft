#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>

namespace kc::engine {
    class Registries {
    public:
        static void build();
        static bool isBuilt() { return built_.load(); }
        static void waitForBuild() {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [] { return built_.load(); });
        }

    private:
        static void addAllRegistry();

        static std::atomic<bool> built_;
        static std::mutex mutex_;
        static std::condition_variable cv_;
        static std::mutex buildMutex_;
    };
}