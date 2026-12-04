#include "engine/Core/Bootstrapper.hpp"

#include "engine/Event/EventManager.hpp"
#include "engine/Listener/ChunkLifecycleListener.hpp"
#include "engine/Listener/PlayerBlockInteractionListener.hpp"
#include "engine/Listener/PlayerLifecycleListener.hpp"
#include "engine/Listener/ProfilingCaptureListener.hpp"
#include "engine/Listener/RenderRegistryReloadListener.hpp"
#include "engine/Listener/WorldRegistryReloadListener.hpp"
#include "engine/Threads/Engine.hpp"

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
        EventManager::get().registerListener<RenderRegistryReloadListener>();
        EventManager::get().registerListener<WorldRegistryReloadListener>();
        EventManager::get().registerListener<PlayerBlockInteractionListener>();
        EventManager::get().registerListener<PlayerLifecycleListener>();
        EventManager::get().registerListener<ChunkLifecycleListener>();
        EventManager::get().registerListener<ProfilingCaptureListener>();
    }
} // namespace kc::engine