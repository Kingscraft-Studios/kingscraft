#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include <memory>

#include "engine/Util/Ptr.hpp"

namespace kc::engine {

    class DescriptorSetLayout {
    public:
        DescriptorSetLayout(Device& device, const VkDescriptorSetLayoutCreateInfo& info);
        ~DescriptorSetLayout();

        static Ptr<DescriptorSetLayout> adopt(Device& device, VkDescriptorSetLayout layout);

        DescriptorSetLayout(const DescriptorSetLayout&) = delete;
        DescriptorSetLayout& operator=(const DescriptorSetLayout&) = delete;

        DescriptorSetLayout(DescriptorSetLayout&& other) noexcept;
        DescriptorSetLayout& operator=(DescriptorSetLayout&& other) noexcept;

        VkDescriptorSetLayout getHandle() const { return layout_; }
        void reset();

    private:
        explicit DescriptorSetLayout(Device& device);

        Device& device_;
        VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    };

} // namespace kc::engine