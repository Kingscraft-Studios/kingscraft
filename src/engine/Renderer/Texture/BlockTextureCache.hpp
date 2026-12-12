#pragma once

#include "engine/Renderer/Texture/TextureCache.hpp"

namespace kc::engine {

    // Block-specific texture cache: pulls every BlockModel texture out of the
    // block registry, decodes it, and lets TextureCache turn the layers into the
    // bound Vulkan 2D array.
    class BlockTextureCache final : public TextureCache {
    public:
        using TextureCache::TextureCache;

    protected:
        std::vector<TextureLayer> collectLayers() override;
    };

} // namespace kc::engine
