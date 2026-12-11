#include "engine/Renderer/Texture/TextureUpload.hpp"

#include "engine/Renderer/Vulkan/Memory/Buffer.hpp"
#include "engine/Util/StringUtils.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace kc::engine {

    std::unique_ptr<Image> uploadTexture(
        Device& device,
        const TextureUploadInfo& info,
        const std::vector<TextureUploadLayer>& layers) {

        if (layers.empty())
            throw std::runtime_error("texture upload: no layers");
        if (info.width == 0 || info.height == 0)
            throw std::runtime_error("texture upload: invalid extent");
        if (info.mipLevels == 0)
            throw std::runtime_error("texture upload: invalid mip count");

        const uint32_t layerCount = static_cast<uint32_t>(layers.size());
        const VkDeviceSize layerSize = static_cast<VkDeviceSize>(info.width) * info.height * 4;
        const VkDeviceSize totalSize = layerSize * layerCount;

        // Staging lives only for the upload. The Device helpers below submit and
        // wait for idle, so it can be released when this function returns.
        Buffer staging(
            device,
            totalSize,
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        for (size_t i = 0; i < layers.size(); ++i) {
            if (layers[i].pixels == nullptr || layers[i].size != layerSize) {
                // A short layer would read past the end of its source buffer.
                throw std::runtime_error(StringUtils::build(
                    "texture upload: layer {} has {} bytes, expected {}",
                    i, layers[i].size, layerSize));
            }
            staging.write(layers[i].pixels, static_cast<VkDeviceSize>(i) * layerSize, layerSize);
        }

        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.extent.width = info.width;
        imageInfo.extent.height = info.height;
        imageInfo.extent.depth = 1;
        imageInfo.mipLevels = info.mipLevels;
        imageInfo.arrayLayers = layerCount;
        imageInfo.format = info.format;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        if (info.mipLevels > 1)
            imageInfo.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        auto image = std::make_unique<Image>(
            device, imageInfo, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

        // Transition all mip levels to transfer dst.
        device.transitionImageLayout(
            image->getHandle(), info.format,
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            layerCount, info.mipLevels);

        device.copyBufferToImage(
            staging.getHandle(), image->getHandle(),
            info.width, info.height, layerCount);

        if (info.mipLevels == 1) {
            device.transitionImageLayout(
                image->getHandle(), info.format,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                layerCount, info.mipLevels);
            return image;
        }

        // Generate the mip chain.
        VkCommandBuffer cmd = device.beginSingleTimeCommands();

        for (uint32_t mip = 1; mip < info.mipLevels; ++mip) {
            VkImageMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image->getHandle();
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            barrier.subresourceRange.baseMipLevel = mip - 1;
            barrier.subresourceRange.levelCount = 1;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = layerCount;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

            vkCmdPipelineBarrier(cmd,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                0, 0, nullptr, 0, nullptr, 1, &barrier);

            const uint32_t srcW = std::max(1u, info.width >> (mip - 1));
            const uint32_t srcH = std::max(1u, info.height >> (mip - 1));
            const uint32_t dstW = std::max(1u, info.width >> mip);
            const uint32_t dstH = std::max(1u, info.height >> mip);

            VkImageBlit blit{};
            blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blit.srcSubresource.mipLevel = mip - 1;
            blit.srcSubresource.baseArrayLayer = 0;
            blit.srcSubresource.layerCount = layerCount;
            blit.srcOffsets[0] = {0, 0, 0};
            blit.srcOffsets[1] = {
                static_cast<int32_t>(srcW), static_cast<int32_t>(srcH), 1};
            blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blit.dstSubresource.mipLevel = mip;
            blit.dstSubresource.baseArrayLayer = 0;
            blit.dstSubresource.layerCount = layerCount;
            blit.dstOffsets[0] = {0, 0, 0};
            blit.dstOffsets[1] = {
                static_cast<int32_t>(dstW), static_cast<int32_t>(dstH), 1};

            vkCmdBlitImage(cmd,
                image->getHandle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                image->getHandle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                1, &blit, VK_FILTER_LINEAR);

            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

            vkCmdPipelineBarrier(cmd,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                0, 0, nullptr, 0, nullptr, 1, &barrier);
        }

        // Transition the last mip to shader read.
        VkImageMemoryBarrier lastBarrier{};
        lastBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        lastBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        lastBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        lastBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        lastBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        lastBarrier.image = image->getHandle();
        lastBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        lastBarrier.subresourceRange.baseMipLevel = info.mipLevels - 1;
        lastBarrier.subresourceRange.levelCount = 1;
        lastBarrier.subresourceRange.baseArrayLayer = 0;
        lastBarrier.subresourceRange.layerCount = layerCount;
        lastBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        lastBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        vkCmdPipelineBarrier(cmd,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &lastBarrier);

        device.endSingleTimeCommands(cmd);

        return image;
    }

} // namespace kc::engine
