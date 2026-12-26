#pragma once
#include "engine/Renderer/Vulkan/Memory/VmaConfig.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>

namespace kc::engine {

    // Owns the renderer's single VmaAllocator. All Vulkan buffer and image
    // memory goes through this wrapper; raw vkAllocateMemory/vkMapMemory calls
    // must not be used elsewhere.
    class VulkanAllocator {
    public:
        VulkanAllocator(VkInstance instance, VkPhysicalDevice physicalDevice, VkDevice device, uint32_t vulkanApiVersion = VULKAN_API_VERSION);
        ~VulkanAllocator();

        VulkanAllocator(const VulkanAllocator&) = delete;
        VulkanAllocator& operator=(const VulkanAllocator&) = delete;
        VulkanAllocator(VulkanAllocator&&) = delete;
        VulkanAllocator& operator=(VulkanAllocator&&) = delete;

        VmaAllocator getHandle() const { return allocator_; }

        // Maps the VkMemoryPropertyFlags used by existing call sites onto
        // VMA 3.x AUTO usage flags.
        static VmaAllocationCreateInfo makeAllocationInfo(VkMemoryPropertyFlags properties);

        struct BufferResult {
            VkBuffer buffer = VK_NULL_HANDLE;
            VmaAllocation allocation = VK_NULL_HANDLE;
            VkMemoryPropertyFlags memoryProperties = 0;
        };

        struct ImageResult {
            VkImage image = VK_NULL_HANDLE;
            VmaAllocation allocation = VK_NULL_HANDLE;
        };

        BufferResult createBuffer(const VkBufferCreateInfo& bufferInfo, VkMemoryPropertyFlags properties, bool dedicated = false);
        ImageResult createImage(const VkImageCreateInfo& imageInfo, VkMemoryPropertyFlags properties);

        void destroyBuffer(VkBuffer buffer, VmaAllocation allocation);
        void destroyImage(VkImage image, VmaAllocation allocation);

        void* map(VmaAllocation allocation);
        void unmap(VmaAllocation allocation);
        void flush(VmaAllocation allocation, VkDeviceSize offset, VkDeviceSize size);

    private:
        VmaAllocator allocator_ = VK_NULL_HANDLE;
    };

} // namespace kc::engine
