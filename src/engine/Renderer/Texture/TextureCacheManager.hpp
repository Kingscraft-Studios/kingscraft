#pragma once

#include "engine/Renderer/Texture/BlockTextureCache.hpp"
#include <vulkan/vulkan.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace kc::engine {

    class DescriptorPool;
    class DescriptorSetLayout;

    // Texture families are kept in separate descriptor sets so a render domain
    // only carries the bindings it actually uses. Block/terrain, held items and
    // UI each bind the family they need instead of sharing one global set.
    enum class TextureCategory : uint32_t {
        Block = 0,
        Item,
        Count
    };

    // One texture family exposed as a ready-to-bind descriptor set. The manager
    // owns the layout/set/image/sampler; consumers only need this narrow handle.
    // layout and set stay stable across updateFromRegistry(); imageView and
    // sampler are refreshed in place after a texture rebuild.
    struct TextureBinding {
        VkDescriptorSetLayout layout = VK_NULL_HANDLE;
        VkDescriptorSet set = VK_NULL_HANDLE;
        VkImageView imageView = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
        uint32_t layerCount = 0;

        bool valid() const {
            return layout != VK_NULL_HANDLE && set != VK_NULL_HANDLE
                && imageView != VK_NULL_HANDLE && sampler != VK_NULL_HANDLE;
        }
    };

    // Owns every texture cache and one descriptor set per texture family.
    // Caches only produce the texture array; this manager owns the descriptors
    // and hands renderers a TextureBinding for the domain they draw.
    class TextureCacheManager {
    public:
        explicit TextureCacheManager(Device& device);
        ~TextureCacheManager();

        TextureCacheManager(const TextureCacheManager&) = delete;
        TextureCacheManager& operator=(const TextureCacheManager&) = delete;

        // Rebuilds every owned cache from its registry source, then rewrites
        // that family's descriptor set so it points at the new image view and
        // sampler. The caller must idle the device first if the sets were bound.
        void updateFromRegistry();

        // Per-domain bindings. Block is always present. Item becomes valid once
        // its cache is registered; until then the returned binding is empty.
        const TextureBinding& getBlockTextures() const;
        const TextureBinding& getItemTextures() const;
        const TextureBinding& getTextures(TextureCategory category) const;

    private:
        struct CacheBinding {
            std::unique_ptr<TextureCache> cache;
            std::unique_ptr<DescriptorSetLayout> layout;
            std::unique_ptr<DescriptorPool> pool;
            VkDescriptorSet set = VK_NULL_HANDLE;
            TextureBinding binding;
        };

        // Creates the family's layout/pool/set. Called once per cache, so adding
        // ItemTextureCache later is a single registration in the constructor.
        void registerCache(TextureCategory category, std::unique_ptr<TextureCache> cache);
        void writeDescriptor(TextureCategory category);

        Device& device_;
        std::array<CacheBinding, static_cast<size_t>(TextureCategory::Count)> slots_;
    };

} // namespace kc::engine
