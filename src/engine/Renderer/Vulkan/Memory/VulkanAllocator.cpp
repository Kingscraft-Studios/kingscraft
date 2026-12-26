#define VMA_IMPLEMENTATION
#include "engine/Renderer/Vulkan/Memory/VulkanAllocator.hpp"

#include <stdexcept>
#include <string>

namespace kc::engine {

    static void checkVma(VkResult result, const char* what) {
        if (result == VK_SUCCESS) return;
        throw std::runtime_error(std::string(what) + " (VMA/Vulkan error " + std::to_string(static_cast<int>(result)) + ")");
    }

    VulkanAllocator::VulkanAllocator(VkInstance instance, VkPhysicalDevice physicalDevice, VkDevice device, uint32_t vulkanApiVersion) {
        VmaAllocatorCreateInfo createInfo{};
        createInfo.flags = 0;
        createInfo.physicalDevice = physicalDevice;
        createInfo.device = device;
        createInfo.instance = instance;
        createInfo.vulkanApiVersion = vulkanApiVersion;

        checkVma(vmaCreateAllocator(&createInfo, &allocator_), "failed to create VMA allocator");
    }

    VulkanAllocator::~VulkanAllocator() {
        if (allocator_ != VK_NULL_HANDLE) {
            vmaDestroyAllocator(allocator_);
            allocator_ = VK_NULL_HANDLE;
        }
    }

    VmaAllocationCreateInfo VulkanAllocator::makeAllocationInfo(VkMemoryPropertyFlags properties) {
        VmaAllocationCreateInfo info{};
        info.usage = VMA_MEMORY_USAGE_AUTO;

        if (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
            // Every host-visible buffer in the renderer is written sequentially
            // and mapped for its whole lifetime (including StagingArena).
            info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                         VMA_ALLOCATION_CREATE_MAPPED_BIT;
        } else {
            info.preferredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        }
        return info;
    }

    VulkanAllocator::BufferResult VulkanAllocator::createBuffer(const VkBufferCreateInfo& bufferInfo, VkMemoryPropertyFlags properties, bool dedicated) {
        VmaAllocationCreateInfo allocInfo = makeAllocationInfo(properties);
        if (dedicated) {
            allocInfo.flags |= VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
        }
        BufferResult result{};
        checkVma(vmaCreateBuffer(allocator_, &bufferInfo, &allocInfo, &result.buffer, &result.allocation, nullptr), "failed to allocate buffer");
        return result;
    }

    VulkanAllocator::ImageResult VulkanAllocator::createImage(const VkImageCreateInfo& imageInfo, VkMemoryPropertyFlags properties) {
        VmaAllocationCreateInfo allocInfo = makeAllocationInfo(properties);
        ImageResult result{};
        checkVma(vmaCreateImage(allocator_, &imageInfo, &allocInfo, &result.image, &result.allocation, nullptr), "failed to allocate image");
        return result;
    }

    void VulkanAllocator::destroyBuffer(VkBuffer buffer, VmaAllocation allocation) {
        if (buffer != VK_NULL_HANDLE || allocation != VK_NULL_HANDLE) {
            vmaDestroyBuffer(allocator_, buffer, allocation);
        }
    }

    void VulkanAllocator::destroyImage(VkImage image, VmaAllocation allocation) {
        if (image != VK_NULL_HANDLE || allocation != VK_NULL_HANDLE) {
            vmaDestroyImage(allocator_, image, allocation);
        }
    }

    void* VulkanAllocator::map(VmaAllocation allocation) {
        void* data = nullptr;
        checkVma(vmaMapMemory(allocator_, allocation, &data), "failed to map allocation");
        return data;
    }

    void VulkanAllocator::unmap(VmaAllocation allocation) {
        vmaUnmapMemory(allocator_, allocation);
    }

    void VulkanAllocator::flush(VmaAllocation allocation, VkDeviceSize offset, VkDeviceSize size) {
        checkVma(vmaFlushAllocation(allocator_, allocation, offset, size), "failed to flush allocation");
    }

} // namespace kc::engine
