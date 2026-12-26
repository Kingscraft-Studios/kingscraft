#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Memory/VulkanAllocator.hpp"

namespace kc::engine {

    class Image {
    public:
        Image(Device& device, const VkImageCreateInfo& info, VkMemoryPropertyFlags properties);
        ~Image();

        Image(const Image&) = delete;
        Image& operator=(const Image&) = delete;

        Image(Image&& other) noexcept;
        Image& operator=(Image&& other) noexcept;

        VkImage getHandle() const { return image_; }
        void reset();

    private:
        Device& device_;
        VkImage image_ = VK_NULL_HANDLE;
        VmaAllocation allocation_ = nullptr;
    };

} // namespace kc::engine
