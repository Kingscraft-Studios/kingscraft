#pragma once
#include "engine/IO/Cache/Storage/PipelineCacheStorage.hpp"
#include "engine/IO/Cache/Storage/ShaderCacheStorage.hpp"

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
