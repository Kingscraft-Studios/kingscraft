#include "engine/Renderer/Vulkan/Memory/Buffer.hpp"
#include <cstring>

namespace kc::engine {

    Buffer::Buffer(Device& device, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, bool dedicated) : device_(device),
                        size_(size), usage_(usage) {

        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = size_;
        bufferInfo.usage = usage_;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        auto result = device_.getAllocator().createBuffer(bufferInfo, properties, dedicated);
        buffer_ = result.buffer;
        allocation_ = result.allocation;
        memoryProperties_ = result.memoryProperties;
    }

    Buffer::~Buffer() {
        if (mapped_) unmap();
        device_.getAllocator().destroyBuffer(buffer_, allocation_);
        buffer_ = VK_NULL_HANDLE;
        allocation_ = nullptr;
    }

    void* Buffer::map() {
        if (mapped_) return mapped_;
        mapped_ = device_.getAllocator().map(allocation_);
        return mapped_;
    }

    void Buffer::unmap() {
        if (mapped_) {
            device_.getAllocator().unmap(allocation_);
            mapped_ = nullptr;
        }
    }

    void Buffer::flush(VkDeviceSize offset, VkDeviceSize size) {
        if (memoryProperties_ & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) return;
        device_.getAllocator().flush(allocation_, offset, size);
    }

    void Buffer::write(const void* data, VkDeviceSize offset, VkDeviceSize size) {
        if (size == VK_WHOLE_SIZE) size = size_;
        void* dst = static_cast<char*>(map()) + offset;
        std::memcpy(dst, data, static_cast<size_t>(size));
        flush(offset, size);
    }

} // namespace kc::engine
