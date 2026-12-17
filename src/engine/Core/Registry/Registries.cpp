#include "engine/Core/Registry/Registries.hpp"

#include "engine/Core/Registry/RegistryCatalog.hpp"
#include "../../Event/Core/EventManager.hpp"
#include "engine/Event/Events/RegistryBuildEvent.hpp"

namespace kc::engine {
    std::atomic<bool> Registries::built_{false};
    std::mutex Registries::mutex_;
    std::condition_variable Registries::cv_;
    std::mutex Registries::buildMutex_;

    void Registries::build() {
        std::lock_guard<std::mutex> lock(buildMutex_);
        if (built_.load()) return;

        addAllRegistry();

        {
            std::lock_guard<std::mutex> readyLock(mutex_);
            built_.store(true);
        }
        cv_.notify_all();

        // Plug point for mods/misc code to register or hook registry-related content.
        EventManager::get().callEvent<RegistryBuildEvent>();
    }

    void Registries::addAllRegistry() {
        RegistryCatalog::buildAll();
    }
} // namespace kc::engine