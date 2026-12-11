#include "engine/Renderer/Texture/TextureCache.hpp"
#include "engine/Renderer/Texture/TextureUpload.hpp"
#include "engine/Renderer/Texture/FallbackTexture.hpp"
#include "engine/Renderer/Vulkan/Descriptor/DescriptorPool.hpp"
#include "engine/Renderer/Vulkan/Descriptor/DescriptorSetLayout.hpp"
#include "engine/Renderer/Vulkan/Memory/ImageView.hpp"
#include "engine/Renderer/Vulkan/Memory/Image.hpp"
#include "engine/Renderer/Texture/Sampler.hpp"
#include "engine/Bus/Message.hpp"
#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"
#include <stb_image.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace kc::engine {

    namespace {

        // One slot per texture the registry declares. A failed slot keeps its
        // position so the mesher's layer index never shifts.
        struct SourceLayer {
            std::vector<unsigned char> pixels;  // RGBA8, empty when this is a fallback
            int width = 0;
            int height = 0;
            std::string path;
            const char* failure = nullptr;
        };

        std::vector<unsigned char> resizeRgba(const std::vector<unsigned char>& src,
                                              int srcW, int srcH, int dstW, int dstH) {
            std::vector<unsigned char> out(static_cast<size_t>(dstW) * dstH * 4);
            for (int y = 0; y < dstH; ++y) {
                const int sy = static_cast<int>(static_cast<int64_t>(y) * srcH / dstH);
                const size_t srcRow = static_cast<size_t>(sy) * srcW;
                const size_t dstRow = static_cast<size_t>(y) * dstW;
                for (int x = 0; x < dstW; ++x) {
                    const int sx = static_cast<int>(static_cast<int64_t>(x) * srcW / dstW);
                    const unsigned char* s = &src[(srcRow + sx) * 4];
                    unsigned char* d = &out[(dstRow + x) * 4];
                    d[0] = s[0];
                    d[1] = s[1];
                    d[2] = s[2];
                    d[3] = s[3];
                }
            }
            return out;
        }

        void warn(const std::string& message) {
            LogUtils::warn(ThreadName::Renderer, "Textures", message);
        }

        void error(const std::string& message) {
            LogUtils::error(ThreadName::Renderer, "Textures", message);
        }

    } // namespace

    // Everything a bound atlas owns. Built aside and swapped in only once every
    // GPU resource exists, so a failed rebuild cannot leave the world with a
    // half-destroyed texture.
    struct TextureCache::Atlas {
        std::unique_ptr<Image> image;
        std::unique_ptr<ImageView> view;
        std::unique_ptr<Sampler> sampler;
        std::unique_ptr<DescriptorSetLayout> layout;
        std::unique_ptr<DescriptorPool> pool;
        VkDescriptorSet set = VK_NULL_HANDLE;

        uint32_t layerCount = 0;
        uint32_t mipLevels = 0;
        int width = 0;
        int height = 0;

        ~Atlas() {
            if (pool && set != VK_NULL_HANDLE) pool->freeSet(set);
            set = VK_NULL_HANDLE;
            pool.reset();
            layout.reset();
            sampler.reset();
            view.reset();
            image.reset();
        }
    };

    TextureCache::TextureCache(Device& device) : device_(device) {}

    TextureCache::~TextureCache() = default;

    VkDescriptorSetLayout TextureCache::getLayout() const {
        return atlas_ && atlas_->layout ? atlas_->layout->getHandle() : VK_NULL_HANDLE;
    }

    VkDescriptorSet TextureCache::getDescriptorSet() const {
        return atlas_ ? atlas_->set : VK_NULL_HANDLE;
    }

    VkImageView TextureCache::getImageView() const {
        return atlas_ && atlas_->view ? atlas_->view->getHandle() : VK_NULL_HANDLE;
    }

    VkSampler TextureCache::getSampler() const {
        return atlas_ && atlas_->sampler ? atlas_->sampler->getHandle() : VK_NULL_HANDLE;
    }

    uint32_t TextureCache::getLayerCount() const {
        return atlas_ ? atlas_->layerCount : 0;
    }

    void TextureCache::updateFromRegistry() {
        auto& registry = Registry<Block>::getRegistry();

        // Decode one layer per declared texture slot, in registry order. Failures
        // keep their slot (instead of being skipped) so the layer indices the
        // mesher computes stay valid and never shift onto a neighbour's texture.
        std::vector<SourceLayer> source;

        registry.forEach([&source](uint64_t, Block& block) {
            const auto& model = block.getModel();
            for (const auto& texData : model.getTextures()) {
                SourceLayer layer;
                layer.path = texData.sourcePath;

                if (!texData.isValid()) {
                    layer.failure = "read failed";
                    source.push_back(std::move(layer));
                    continue;
                }

                int w = 0, h = 0, channels = 0;
                unsigned char* pixels = stbi_load_from_memory(
                    reinterpret_cast<const stbi_uc*>(texData.rawData.data()),
                    static_cast<int>(texData.rawData.size()),
                    &w, &h, &channels, STBI_rgb_alpha);
                if (!pixels || w <= 0 || h <= 0) {
                    if (pixels) stbi_image_free(pixels);
                    layer.failure = "decode failed";
                    source.push_back(std::move(layer));
                    continue;
                }

                layer.width = w;
                layer.height = h;
                layer.pixels.assign(pixels, pixels + static_cast<size_t>(w) * h * 4);
                stbi_image_free(pixels);
                source.push_back(std::move(layer));
            }
        });

        // Patch per-block texture base offsets so the mesher can compute the
        // global layer. Layer i is now exactly the i-th slot collected above.
        {
            int globalIdx = 0;
            registry.forEach([&globalIdx](uint64_t, Block& b) {
                b.setTextureBaseOffset(globalIdx);
                globalIdx += static_cast<int>(b.getModel().getTextures().size());
            });
        }

        // A VkImage has a single extent, so normalise every layer to the largest
        // declared texture (never to the first one: a 16x16 file must not shrink
        // a 32x32 pack). With nothing decodable, use the fallback tile size.
        int texW = 0, texH = 0;
        for (const auto& layer : source) {
            if (layer.failure) continue;
            texW = std::max(texW, layer.width);
            texH = std::max(texH, layer.height);
        }

        if (source.empty()) {
            // No texture slots at all: keep one stand-in layer so the descriptor
            // set is never empty and the pipeline always has something bound.
            source.emplace_back();
            source.back().failure = "no textures registered";
        }

        if (texW == 0 || texH == 0) texW = texH = FallbackTexture::SIZE;

        const std::vector<unsigned char> fallbackPixels = FallbackTexture::checkerboard(texW, texH);

        int fallbackCount = 0;
        int resizedCount = 0;
        std::vector<std::vector<unsigned char>> layerPixels;
        layerPixels.reserve(source.size());

        for (auto& layer : source) {
            if (layer.failure) {
                layerPixels.push_back(fallbackPixels);
                ++fallbackCount;
                const std::string_view name = layer.path.empty()
                    ? std::string_view("texture slot")
                    : std::string_view(layer.path);
                warn(StringUtils::build("{}: {} -> missing-texture placeholder", name, layer.failure));
                continue;
            }

            if (layer.width != texW || layer.height != texH) {
                const std::string from = StringUtils::build("{}x{}", layer.width, layer.height);
                const std::string to = StringUtils::build("{}x{}", texW, texH);
                layerPixels.push_back(resizeRgba(layer.pixels, layer.width, layer.height, texW, texH));
                ++resizedCount;
                warn(StringUtils::build("{}: {} -> resized to {}", layer.path, from, to));
            } else {
                layerPixels.push_back(std::move(layer.pixels));
            }
        }

        const uint32_t layerCount = static_cast<uint32_t>(layerPixels.size());
        std::unique_ptr<Atlas> built;

        try {
            built = buildAtlas(layerPixels, texW, texH);
        } catch (const std::runtime_error& e) {
            error(StringUtils::build("atlas build failed ({})", e.what()));

            if (atlas_) {
                error(StringUtils::build("keeping previous atlas ({} layers {}x{})",
                      atlas_->layerCount, atlas_->width, atlas_->height));
                return;
            }

            // Nothing has ever been bound: build a checkerboard atlas with the
            // same layer count so every mesh layer index stays in range.
            warn(StringUtils::build("no previous atlas, using fallback atlas ({} layers)", layerCount));
            const std::vector<std::vector<unsigned char>> allFallback(
                layerCount, FallbackTexture::checkerboard(FallbackTexture::SIZE, FallbackTexture::SIZE));
            try {
                built = buildAtlas(allFallback, FallbackTexture::SIZE, FallbackTexture::SIZE);
            } catch (const std::runtime_error& fatal) {
                // Device lost or out of memory: there is nothing sensible left
                // to render with, and retrying would only hide the failure.
                error(StringUtils::build("fallback atlas build failed ({})", fatal.what()));
                throw;
            }
            fallbackCount = static_cast<int>(layerCount);
            resizedCount = 0;
        }

        LogUtils::info(ThreadName::Renderer,
            "Textures", StringUtils::build("atlas rebuilt: {} layers ({} fallback, {} resized) {}x{} mips {}",
            built->layerCount, fallbackCount, resizedCount, built->width, built->height,
            built->mipLevels));

        atlas_ = std::move(built);
    }

    std::unique_ptr<TextureCache::Atlas> TextureCache::buildAtlas(
        const std::vector<std::vector<unsigned char>>& layers, int width, int height) {

        if (layers.empty())
            throw std::runtime_error("no layers to upload");
        if (width <= 0 || height <= 0)
            throw std::runtime_error("invalid atlas extent");

        auto atlas = std::make_unique<Atlas>();
        atlas->layerCount = static_cast<uint32_t>(layers.size());
        atlas->width = width;
        atlas->height = height;
        atlas->mipLevels = static_cast<uint32_t>(
            std::floor(std::log2(static_cast<double>(std::max(width, height))))) + 1;

        std::vector<TextureUploadLayer> uploadLayers;
        uploadLayers.reserve(layers.size());
        for (const auto& layer : layers) {
            uploadLayers.push_back({
                layer.data(),
                static_cast<VkDeviceSize>(layer.size())
            });
        }

        atlas->image = uploadTexture(
            device_,
            {
                static_cast<uint32_t>(width),
                static_cast<uint32_t>(height),
                atlas->mipLevels,
                VK_FORMAT_R8G8B8A8_SRGB,
            },
            uploadLayers);

        atlas->view = std::make_unique<ImageView>(
            device_, atlas->image->getHandle(), VK_FORMAT_R8G8B8A8_SRGB,
            VK_IMAGE_ASPECT_COLOR_BIT,
            atlas->mipLevels, 0,
            VK_IMAGE_VIEW_TYPE_2D_ARRAY,
            atlas->layerCount);

        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_NEAREST;
        samplerInfo.minFilter = VK_FILTER_NEAREST;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.anisotropyEnable = VK_FALSE;
        samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
        samplerInfo.unnormalizedCoordinates = VK_FALSE;
        samplerInfo.compareEnable = VK_FALSE;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        samplerInfo.minLod = 0.0f;
        samplerInfo.maxLod = static_cast<float>(atlas->mipLevels);
        samplerInfo.mipLodBias = 0.0f;

        atlas->sampler = std::make_unique<Sampler>(device_, samplerInfo);

        VkDescriptorSetLayoutBinding layoutBinding{};
        layoutBinding.binding = 0;
        layoutBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        layoutBinding.descriptorCount = 1;
        layoutBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        VkDescriptorSetLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = 1;
        layoutInfo.pBindings = &layoutBinding;

        atlas->layout = std::make_unique<DescriptorSetLayout>(device_, layoutInfo);

        VkDescriptorPoolSize poolSize{};
        poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        poolSize.descriptorCount = 1;

        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        poolInfo.poolSizeCount = 1;
        poolInfo.pPoolSizes = &poolSize;
        poolInfo.maxSets = 1;

        atlas->pool = std::make_unique<DescriptorPool>(device_, poolInfo);

        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = atlas->pool->getHandle();
        allocInfo.descriptorSetCount = 1;
        VkDescriptorSetLayout layoutHandle = atlas->layout->getHandle();
        allocInfo.pSetLayouts = &layoutHandle;

        if (vkAllocateDescriptorSets(device_.device(), &allocInfo, &atlas->set) != VK_SUCCESS)
            throw std::runtime_error("failed to allocate texture cache descriptor set!");

        VkDescriptorImageInfo imageInfoDesc{};
        imageInfoDesc.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        imageInfoDesc.imageView = atlas->view->getHandle();
        imageInfoDesc.sampler = atlas->sampler->getHandle();

        VkWriteDescriptorSet descriptorWrite{};
        descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrite.dstSet = atlas->set;
        descriptorWrite.dstBinding = 0;
        descriptorWrite.dstArrayElement = 0;
        descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrite.descriptorCount = 1;
        descriptorWrite.pImageInfo = &imageInfoDesc;

        vkUpdateDescriptorSets(device_.device(), 1, &descriptorWrite, 0, nullptr);

        return atlas;
    }

} // namespace kc::engine
