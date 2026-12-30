#pragma once
#include "engine/IO/Cache/PipelineCache.hpp"
#include "engine/IO/Cache/ShaderCache.hpp"

namespace kc::engine {
    class CacheManager {
    public:
        PipelineCache& getPipelineCache() { return pipelineCacheStorage; }
        ShaderCache& getShaderCache() { return shaderCacheStorage; }
    private:
        PipelineCache pipelineCacheStorage;
        ShaderCache shaderCacheStorage;
    };
}
