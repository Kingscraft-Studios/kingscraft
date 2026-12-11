#include "engine/Renderer/Texture/FallbackTexture.hpp"
#include "engine/Renderer/Texture/TextureUpload.hpp"

#include <algorithm>
#include <cstdint>

namespace kc::engine {

    std::vector<unsigned char> FallbackTexture::checkerboard(int w, int h) {
        if (w <= 0 || h <= 0) return {};

        const int cell = std::max(1, std::min(w, h) / 2);
        std::vector<unsigned char> pixels(static_cast<size_t>(w) * h * 4);

        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const bool magenta = ((x / cell) + (y / cell)) % 2 == 0;
                unsigned char* p = &pixels[(static_cast<size_t>(y) * w + x) * 4];
                p[0] = magenta ? 255 : 0;   // R
                p[1] = 0;                   // G
                p[2] = magenta ? 255 : 0;   // B
                p[3] = 255;                 // A
            }
        }
        return pixels;
    }

    VkSamplerCreateInfo FallbackTexture::samplerInfo(uint32_t mipLevels) {
        VkSamplerCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        info.magFilter = VK_FILTER_NEAREST;
        info.minFilter = VK_FILTER_NEAREST;
        info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        info.anisotropyEnable = VK_FALSE;
        info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_WHITE;
        info.unnormalizedCoordinates = VK_FALSE;
        info.compareEnable = VK_FALSE;
        info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        info.minLod = 0.0f;
        info.maxLod = mipLevels > 0 ? static_cast<float>(mipLevels - 1) : 0.0f;
        return info;
    }

    FallbackTexture::FallbackTexture(Device& device) {
        constexpr uint32_t mipLevels = 1;

        const std::vector<unsigned char> pixels = checkerboard(SIZE, SIZE);
        const std::vector<TextureUploadLayer> layers{{
            pixels.data(),
            static_cast<VkDeviceSize>(pixels.size())
        }};

        image_ = uploadTexture(
            device,
            {
                static_cast<uint32_t>(SIZE),
                static_cast<uint32_t>(SIZE),
                mipLevels,
                VK_FORMAT_R8G8B8A8_SRGB,
            },
            layers);

        // A one-layer array view, matching the block atlas this stands in for.
        view_ = std::make_unique<ImageView>(
            device,
            image_->getHandle(),
            VK_FORMAT_R8G8B8A8_SRGB,
            VK_IMAGE_ASPECT_COLOR_BIT,
            mipLevels,
            0,
            VK_IMAGE_VIEW_TYPE_2D_ARRAY,
            1);

        sampler_ = std::make_unique<Sampler>(device, samplerInfo(mipLevels));
    }

} // namespace kc::engine
