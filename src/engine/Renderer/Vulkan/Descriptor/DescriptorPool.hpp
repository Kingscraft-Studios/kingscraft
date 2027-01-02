#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include <memory>

#include "engine/Util/Ptr.hpp"

namespace kc::engine {

    class DescriptorPool {
    public:
        DescriptorPool(Device& device, const VkDescriptorPoolCreateInfo& info);
        ~DescriptorPool();

        static Ptr<DescriptorPool> adopt(Device& device, VkDescriptorPool pool);

        DescriptorPool(const DescriptorPool&) = delete;
        DescriptorPool& operator=(const DescriptorPool&) = delete;

        DescriptorPool(DescriptorPool&& other) noexcept;
        DescriptorPool& operator=(DescriptorPool&& other) noexcept;

        VkDescriptorPool getHandle() const { return pool_; }

        // Releases a set back to this pool. The pool must have been created
        // with VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT.
        void freeSet(VkDescriptorSet set);

        void reset();

    private:
        explicit DescriptorPool(Device& device);

        Device& device_;
        VkDescriptorPool pool_ = VK_NULL_HANDLE;
    };

} // namespace kc::engine