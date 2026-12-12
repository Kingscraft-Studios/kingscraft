#include "engine/Renderer/Texture/TextureCacheManager.hpp"

#include "engine/Renderer/Vulkan/Descriptor/DescriptorPool.hpp"
#include "engine/Renderer/Vulkan/Descriptor/DescriptorSetLayout.hpp"
#include <stdexcept>
#include <vector>

namespace kc::engine {

    namespace {
        constexpr uint32_t BINDING_COUNT = static_cast<uint32_t>(TextureCategory::Count);
    }

    TextureCacheManager::TextureCacheManager(Device& device)
        : device_(device),
          blockTextureCache_(std::make_unique<BlockTextureCache>(device)) {

        caches_.resize(static_cast<size_t>(TextureCategory::Count), nullptr);
        caches_[static_cast<size_t>(TextureCategory::Block)] = blockTextureCache_.get();

        std::vector<VkDescriptorSetLayoutBinding> bindings(BINDING_COUNT);
        for (uint32_t i = 0; i < BINDING_COUNT; ++i) {
            bindings[i].binding = i;
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }

        VkDescriptorSetLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = BINDING_COUNT;
        layoutInfo.pBindings = bindings.data();
        layout_ = std::make_unique<DescriptorSetLayout>(device_, layoutInfo);

        VkDescriptorPoolSize poolSize;
        poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        poolSize.descriptorCount = BINDING_COUNT;

        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        poolInfo.poolSizeCount = 1;
        poolInfo.pPoolSizes = &poolSize;
        poolInfo.maxSets = 1;
        pool_ = std::make_unique<DescriptorPool>(device_, poolInfo);

        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = pool_->getHandle();
        allocInfo.descriptorSetCount = 1;
        VkDescriptorSetLayout layoutHandle = layout_->getHandle();
        allocInfo.pSetLayouts = &layoutHandle;

        if (vkAllocateDescriptorSets(device_.device(), &allocInfo, &set_) != VK_SUCCESS)
            throw std::runtime_error("failed to allocate unified texture descriptor set!");
    }

    TextureCacheManager::~TextureCacheManager() {
        if (pool_ && set_ != VK_NULL_HANDLE) pool_->freeSet(set_);
        set_ = VK_NULL_HANDLE;
    }

    void TextureCacheManager::updateFromRegistry() {
        for (TextureCache* cache : caches_)
            if (cache) cache->updateFromRegistry();

        writeDescriptors();
    }

    VkDescriptorSetLayout TextureCacheManager::getLayout() const {
        return layout_ ? layout_->getHandle() : VK_NULL_HANDLE;
    }

    VkDescriptorSet TextureCacheManager::getDescriptorSet() const {
        return set_;
    }

    VkImageView TextureCacheManager::getImageView(TextureCategory category) const {
        TextureCache* cache = cacheFor(category);
        return cache ? cache->getImageView() : VK_NULL_HANDLE;
    }

    VkSampler TextureCacheManager::getSampler(TextureCategory category) const {
        TextureCache* cache = cacheFor(category);
        return cache ? cache->getSampler() : VK_NULL_HANDLE;
    }

    uint32_t TextureCacheManager::getLayerCount(TextureCategory category) const {
        TextureCache* cache = cacheFor(category);
        return cache ? cache->getLayerCount() : 0;
    }

    TextureCache* TextureCacheManager::cacheFor(TextureCategory category) const {
        const size_t index = static_cast<size_t>(category);
        if (index >= caches_.size()) return nullptr;
        return caches_[index];
    }

    void TextureCacheManager::writeDescriptors() {
        std::vector<VkDescriptorImageInfo> imageInfos;
        std::vector<VkWriteDescriptorSet> writes;
        imageInfos.reserve(BINDING_COUNT);
        writes.reserve(BINDING_COUNT);

        for (uint32_t i = 0; i < BINDING_COUNT; ++i) {
            TextureCache* cache = caches_[i];
            if (!cache) continue;

            VkImageView view = cache->getImageView();
            VkSampler sampler = cache->getSampler();
            if (view == VK_NULL_HANDLE || sampler == VK_NULL_HANDLE) continue;

            VkDescriptorImageInfo info{};
            info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            info.imageView = view;
            info.sampler = sampler;
            imageInfos.push_back(info);

            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = set_;
            write.dstBinding = i;
            write.dstArrayElement = 0;
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.descriptorCount = 1;
            writes.push_back(write);
        }

        // Point every write at its image info after the vectors are stable.
        for (size_t i = 0; i < writes.size(); ++i)
            writes[i].pImageInfo = &imageInfos[i];

        if (!writes.empty())
            vkUpdateDescriptorSets(device_.device(),
                static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }

} // namespace kc::engine
