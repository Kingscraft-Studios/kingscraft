#pragma once

#include "engine/Renderer/Texture/BlockTextureCache.hpp"
#include <vulkan/vulkan.h>
#include <cstdint>
#include <memory>
#include <vector>

namespace kc::engine {

    class DescriptorPool;
    class DescriptorSetLayout;

    // Which backing texture array a binding in the shared descriptor set refers
    // to. The enumerator value is the binding index, so new caches are added by
    // adding an enumerator and registering the cache in the same order.
    enum class TextureCategory : uint32_t {
        Block = 0,
        Count
    };

    // Owns every texture cache and the single descriptor set that exposes all of
    // them at once. Consumers bind one set and pick a category by binding index
    // instead of juggling one descriptor set per cache type.
    class TextureCacheManager {
    public:
        explicit TextureCacheManager(Device& device);
        ~TextureCacheManager();

        TextureCacheManager(const TextureCacheManager&) = delete;
        TextureCacheManager& operator=(const TextureCacheManager&) = delete;

        // Rebuilds every owned cache from its registry source, then rewrites the
        // shared descriptor set so it points at the new image views/samplers. The
        // caller must idle the device first if the set was already bound.
        void updateFromRegistry();

        // One set for every category; binding N is TextureCategory N.
        VkDescriptorSetLayout getLayout() const;
        VkDescriptorSet getDescriptorSet() const;

        // Per-category handles for consumers that need the raw texture (layout,
        // dimensions, custom bindings) rather than the shared set.
        VkImageView getImageView(TextureCategory category) const;
        VkSampler getSampler(TextureCategory category) const;
        uint32_t getLayerCount(TextureCategory category) const;

    private:
        TextureCache* cacheFor(TextureCategory category) const;
        void writeDescriptors();

        Device& device_;
        std::unique_ptr<BlockTextureCache> blockTextureCache_;

        // Indexed by TextureCategory; registration order and binding order match.
        std::vector<TextureCache*> caches_;

        std::unique_ptr<DescriptorSetLayout> layout_;
        std::unique_ptr<DescriptorPool> pool_;
        VkDescriptorSet set_ = VK_NULL_HANDLE;
    };

} // namespace kc::engine
