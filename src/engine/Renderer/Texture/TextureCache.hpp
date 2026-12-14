#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include <vulkan/vulkan.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kc::engine {

    // One slot per texture a cache's source declares. A failed slot keeps its
    // position so the consumer's layer index never shifts.
    struct TextureLayer {
        std::vector<unsigned char> pixels;  // RGBA8, empty when this is a fallback
        int width = 0;
        int height = 0;
        std::string sourcePath;
        const char* failure = nullptr;
    };

    // Owns one homogeneous texture array (image, view, sampler) built from an
    // implementation's collectLayers(). Descriptor-set ownership lives one level
    // up in TextureCacheManager, which exposes each cache as its own binding.
    class TextureCache {
    public:
        explicit TextureCache(Device& device);
        virtual ~TextureCache();

        TextureCache(const TextureCache&) = delete;
        TextureCache& operator=(const TextureCache&) = delete;

        // Rebuilds the texture array from collectLayers(). Never leaves the
        // cache without a bound texture: a layer that fails to read or decode
        // becomes the global missing-texture checkerboard, and a failure while
        // creating GPU resources keeps the previous array (or falls back to an
        // all-checkerboard one). Only device loss / out-of-memory escapes, and
        // those are fatal.
        //
        // The image view and sampler are replaced, so the caller must idle the
        // device (nothing may still reference the old array) and rewrite any
        // descriptor set that pointed at them.
        void updateFromRegistry();

        VkImageView getImageView() const;
        VkSampler getSampler() const;
        uint32_t getLayerCount() const;

    protected:
        // Implementations collect their texture sources in registry order and
        // return them as decoded RGBA8 layers. Failed slots must remain present
        // (with failure set) so the layer indices stay stable.
        virtual std::vector<TextureLayer> collectLayers() = 0;

    private:
        struct TextureArray;

        void rebuild(std::vector<TextureLayer> layers);

        std::unique_ptr<TextureArray> buildTextureArray(
            const std::vector<std::vector<unsigned char>>& layers,
            int width, int height);

        Device& device_;
        std::unique_ptr<TextureArray> array_;
    };

} // namespace kc::engine
