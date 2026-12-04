#pragma once
#include "engine/Cache/Storage/PipelineCacheStorage.hpp"
#include "engine/Cache/Storage/ShaderCacheStorage.hpp"

namespace kc::engine {
    class CacheManager {
    public:
        PipelineCacheStorage& getPipelineCache() { return pipelineCacheStorage; }
        ShaderCacheStorage& getShaderCache() { return shaderCacheStorage; }
    private:
        PipelineCacheStorage pipelineCacheStorage;
        ShaderCacheStorage shaderCacheStorage;
    };
}
