#include "engine/Core/Bootstrapper.hpp"

#include "engine/Core/Threading/Threads/Engine.hpp"

namespace kc::engine {

    Ptr<Bootstrapper> Bootstrapper::instance_ = nullptr;

    void Bootstrapper::Init() {
        instance_ = MakePtr<Bootstrapper>();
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
    }
} // namespace kc::engine