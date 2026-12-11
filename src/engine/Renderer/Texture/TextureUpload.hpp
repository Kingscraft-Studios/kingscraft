#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Memory/Image.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace kc::engine {

    // One tightly packed RGBA8 layer. All callers currently use that format, so
    // the uploader validates against width * height * 4 and uploads the layers
    // as a single 2D image array.
    struct TextureUploadLayer {
        const void* pixels = nullptr;
        VkDeviceSize size = 0;
    };

    struct TextureUploadInfo {
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t mipLevels = 1;
        VkFormat format = VK_FORMAT_R8G8B8A8_SRGB;
    };

    // Creates a device-local image, uploads every layer through a temporary
    // host-visible staging buffer, optionally generates the full mip chain, and
    // returns the image in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL.
    //
    // The staging buffer is released after the submit/wait completes; the
    // caller owns the returned image and is responsible for its view, sampler,
    // and descriptor resources.
    std::unique_ptr<Image> uploadTexture(
        Device& device,
        const TextureUploadInfo& info,
        const std::vector<TextureUploadLayer>& layers);

} // namespace kc::engine
