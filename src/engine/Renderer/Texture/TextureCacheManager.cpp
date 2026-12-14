#include "engine/Renderer/Texture/TextureCacheManager.hpp"

#include "engine/Renderer/Vulkan/Descriptor/DescriptorPool.hpp"
#include "engine/Renderer/Vulkan/Descriptor/DescriptorSetLayout.hpp"
#include <stdexcept>
#include <utility>

namespace kc::engine {

    TextureCacheManager::TextureCacheManager(Device& device)
        : device_(device) {
        // One cache per texture family. Future item textures follow the same
        // path; registering ItemTextureCache here creates its set automatically.
        registerCache(TextureCategory::Block, std::make_unique<BlockTextureCache>(device_));
        // registerCache(TextureCategory::Item, std::make_unique<ItemTextureCache>(device_));
    }

    TextureCacheManager::~TextureCacheManager() = default;

    void TextureCacheManager::updateFromRegistry() {
        for (CacheBinding& slot : slots_)
            if (slot.cache) slot.cache->updateFromRegistry();

        for (uint32_t i = 0; i < static_cast<uint32_t>(TextureCategory::Count); ++i)
            writeDescriptor(static_cast<TextureCategory>(i));
    }

    const TextureBinding& TextureCacheManager::getBlockTextures() const {
        return getTextures(TextureCategory::Block);
    }

    const TextureBinding& TextureCacheManager::getItemTextures() const {
        return getTextures(TextureCategory::Item);
    }

    const TextureBinding& TextureCacheManager::getTextures(TextureCategory category) const {
        return slots_[static_cast<size_t>(category)].binding;
    }

    void TextureCacheManager::registerCache(TextureCategory category,
                                            std::unique_ptr<TextureCache> cache) {
        CacheBinding& slot = slots_[static_cast<size_t>(category)];
        if (slot.cache)
            throw std::logic_error("texture cache already registered for this category");

        slot.cache = std::move(cache);

        // Each family is one descriptor set with one combined image/sampler at
        // binding 0. The set-layout index is chosen by the consumer's pipeline,
        // not baked into a shared global layout.
        VkDescriptorSetLayoutBinding layoutBinding{};
        layoutBinding.binding = 0;
        layoutBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        layoutBinding.descriptorCount = 1;
        layoutBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        VkDescriptorSetLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = 1;
        layoutInfo.pBindings = &layoutBinding;
        slot.layout = std::make_unique<DescriptorSetLayout>(device_, layoutInfo);

        VkDescriptorPoolSize poolSize{};
        poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        poolSize.descriptorCount = 1;

        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        poolInfo.poolSizeCount = 1;
        poolInfo.pPoolSizes = &poolSize;
        poolInfo.maxSets = 1;
        slot.pool = std::make_unique<DescriptorPool>(device_, poolInfo);

        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = slot.pool->getHandle();
        allocInfo.descriptorSetCount = 1;
        VkDescriptorSetLayout layoutHandle = slot.layout->getHandle();
        allocInfo.pSetLayouts = &layoutHandle;

        if (vkAllocateDescriptorSets(device_.device(), &allocInfo, &slot.set) != VK_SUCCESS)
            throw std::runtime_error("failed to allocate texture descriptor set!");

        slot.binding.layout = slot.layout->getHandle();
        slot.binding.set = slot.set;
    }

    void TextureCacheManager::writeDescriptor(TextureCategory category) {
        CacheBinding& slot = slots_[static_cast<size_t>(category)];
        if (!slot.cache || slot.set == VK_NULL_HANDLE) return;

        VkImageView imageView = slot.cache->getImageView();
        VkSampler sampler = slot.cache->getSampler();
        if (imageView == VK_NULL_HANDLE || sampler == VK_NULL_HANDLE) return;

        VkDescriptorImageInfo imageInfo{};
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        imageInfo.imageView = imageView;
        imageInfo.sampler = sampler;

        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = slot.set;
        write.dstBinding = 0;
        write.dstArrayElement = 0;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.descriptorCount = 1;
        write.pImageInfo = &imageInfo;
        vkUpdateDescriptorSets(device_.device(), 1, &write, 0, nullptr);

        slot.binding.imageView = imageView;
        slot.binding.sampler = sampler;
        slot.binding.layerCount = slot.cache->getLayerCount();
    }

} // namespace kc::engine
