#include "engine/Renderer/Vulkan/Descriptor/DescriptorPool.hpp"
#include <stdexcept>

namespace kc::engine {

    DescriptorPool::DescriptorPool(Device& device, const VkDescriptorPoolCreateInfo& info)
        : device_(device) {
        if (vkCreateDescriptorPool(device_.device(), &info, nullptr, &pool_) != VK_SUCCESS) {
            throw std::runtime_error("failed to create descriptor pool!");
        }
    }

    DescriptorPool::DescriptorPool(Device& device)
        : device_(device) {}

    DescriptorPool::~DescriptorPool() {
        if (pool_ != VK_NULL_HANDLE)
            vkDestroyDescriptorPool(device_.device(), pool_, nullptr);
    }

    std::unique_ptr<DescriptorPool> DescriptorPool::adopt(Device& device, VkDescriptorPool pool) {
        std::unique_ptr<DescriptorPool> result(new DescriptorPool(device));
        result->pool_ = pool;
        return result;
    }

    DescriptorPool::DescriptorPool(DescriptorPool&& other) noexcept
        : device_(other.device_), pool_(other.pool_) {
        other.pool_ = VK_NULL_HANDLE;
    }

    DescriptorPool& DescriptorPool::operator=(DescriptorPool&& other) noexcept {
        if (this != &other) {
            if (pool_ != VK_NULL_HANDLE)
                vkDestroyDescriptorPool(device_.device(), pool_, nullptr);
            pool_ = other.pool_;
            other.pool_ = VK_NULL_HANDLE;
        }
        return *this;
    }

    void DescriptorPool::freeSet(VkDescriptorSet set) {
        if (pool_ != VK_NULL_HANDLE && set != VK_NULL_HANDLE)
            vkFreeDescriptorSets(device_.device(), pool_, 1, &set);
    }

    void DescriptorPool::reset() {
        if (pool_ != VK_NULL_HANDLE)
            vkDestroyDescriptorPool(device_.device(), pool_, nullptr);
        pool_ = VK_NULL_HANDLE;
    }

} // namespace kc::engine