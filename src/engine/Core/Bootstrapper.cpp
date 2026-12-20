#include "engine/Core/Bootstrapper.hpp"

#include "engine/Event/Core/EventManager.hpp"
#include "engine/Event/Listeners/ChunkLifecycleListener.hpp"
#include "engine/Event/Listeners/PlayerBlockInteractionListener.hpp"
#include "engine/Core/Threading/Threads/Engine.hpp"

namespace kc::engine {

    std::unique_ptr<Bootstrapper> Bootstrapper::instance_ = nullptr;

    void Bootstrapper::Init() {
        instance_ = std::make_unique<Bootstrapper>();
    }

    void Bootstrapper::Shutdown() {
        instance_.reset();
    }

    Bootstrapper& Bootstrapper::Get() {
        return *instance_;
    }

    void Bootstrapper::load() {
        // Shaders: discovered, validated against the on-disk cache and
        // (re)compiled with shaderc only when new or changed.
        Engine::Get().getCacheManager().getShaderCache().load();

        // Pipeline cache
        Engine::Get().getCacheManager().getPipelineCache().load();

        // Engine-wide event listeners ...
        EventManager::get().registerListener<PlayerBlockInteractionListener>();
        EventManager::get().registerListener<ChunkLifecycleListener>();
    }
} // namespace kc::engine