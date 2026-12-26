#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Memory/VulkanAllocator.hpp"
#include <vector>

namespace kc::engine {

    class Buffer {
    public:
        Buffer(Device& device, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, bool dedicated = false);
        ~Buffer();

        Buffer(const Buffer&) = delete;
        Buffer& operator=(const Buffer&) = delete;

        VkBuffer getHandle() const { return buffer_; }
        VkDeviceSize getSize() const { return size_; }

        void* map();
        void unmap();
        void flush(VkDeviceSize offset = 0, VkDeviceSize size = VK_WHOLE_SIZE);
        void write(const void* data, VkDeviceSize offset = 0, VkDeviceSize size = VK_WHOLE_SIZE);

    private:
        Device& device_;
        VkBuffer buffer_ = VK_NULL_HANDLE;
        VmaAllocation allocation_ = nullptr;
        VkDeviceSize size_;
        VkBufferUsageFlags usage_;
        VkMemoryPropertyFlags memoryProperties_ = 0;
        void* mapped_ = nullptr;
    };

} // namespace kc::engine
