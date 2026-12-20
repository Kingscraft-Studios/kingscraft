// TODO: SSBO Style System
// Two-level indirection: elementId → styleIndex → GpuStyle
// Binding 0: UBO (projection matrix, vertex shader)
// Binding 1: font atlas sampler (fragment shader)
// Binding 2: stylePool SSBO — GpuStyle[64] (vertex shader)
// Binding 3: elementStyles SSBO — uint32_t[1024] (vertex shader)
// Vertex shader does both lookups, passes interpolated style to FS.
// Fragment shader has ZERO SSBO reads — uses varyings only.

#include "engine/Renderer/UI/Engine/UiRenderer.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <glm/gtc/matrix_transform.hpp>

#include "engine/Renderer/Texture/TextureUpload.hpp"
#include "engine/Core/Threading/Threads/Engine.hpp"

namespace kc::engine {

    UiRenderer::UiRenderer(Device& device, DescriptorManager& descriptorManager,
                           const TextureBinding& blockTextures, VkExtent2D extent)
        : device_(device), descriptorManager_(descriptorManager),
          blockTextures_(&blockTextures), extent_(extent) {}

    UiRenderer::~UiRenderer() {
        shutdown();
    }

    void UiRenderer::init() {
        createDescriptorSetLayouts();
        createDescriptorPools();
        createUniformBuffer();
        allocateDescriptorSets();
        for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            updateUiDescriptorSet(i);
        }
        updateUniformBuffer();
        initialized_ = true;
    }

    void UiRenderer::shutdown() {
        if (!initialized_) return;
        for (auto& slot : retiredPipelines_) {
            for (auto& rp : slot) {
                rp.pipeline.reset();
                rp.layout.reset();
            }
            slot.clear();
        }
        for (auto& slot : retiredUiTextures_) slot.clear();
        uiPipeline_.reset();
        pipelineLayout_.reset();
        uiDescriptorSetLayout_.reset();
        uiDescriptorPool_.reset();
        stylePoolBuffer_.reset();
        elementStylesBuffer_.reset();
        uniformBuffer_.reset();
        uiTextureSampler_.reset();
        uiTextureView_.reset();
        uiTextureImage_.reset();
        uiTextureSlots_.clear();
        freeUiTextureSlots_.clear();
        uiTexturesDirty_ = false;
        targetRenderPass_ = VK_NULL_HANDLE;
        initialized_ = false;
    }

    void UiRenderer::resize(VkExtent2D extent) {
        if (!initialized_) return;
        extent_ = extent;
        updateUniformBuffer();
    }

    void UiRenderer::render(VkCommandBuffer cmd, UiBatchQueue& batchQueue, uint32_t frameIndex) {
        if (!initialized_ || extent_.width == 0 || extent_.height == 0) return;
        if (atlasView_ == VK_NULL_HANDLE) return;
        if (targetRenderPass_ == VK_NULL_HANDLE) return;

        currentFrameIndex_ = frameIndex;
        for (auto& rp : retiredPipelines_[frameIndex]) {
            rp.pipeline.reset();
            rp.layout.reset();
        }
        retiredPipelines_[frameIndex].clear();
        retiredUiTextures_[frameIndex].clear();

        {
            std::lock_guard<std::mutex> lock(uiTextureMutex_);
            if (!pendingUiTextureUploads_.empty()) {
                for (auto& up : pendingUiTextureUploads_) {
                    if (up.slot < uiTextureSlots_.size() && uiTextureSlots_[up.slot].allocated) {
                        uiTextureSlots_[up.slot].pixels = std::move(up.pixels);
                    }
                }
                pendingUiTextureUploads_.clear();
                uiTexturesDirty_ = true;
            }
            if (uiTexturesDirty_) {
                rebuildUiTextureArray();
                uiTexturesDirty_ = false;
                uiDescDirtyMask_ |= (1u << MAX_FRAMES_IN_FLIGHT) - 1;
            }
        }

        if (!uiPipeline_) {
            createPipeline();
        }
        if (!uiPipeline_) return;

        uiPipeline_->bind(cmd);

        VkViewport viewport{0.0f, 0.0f,
            static_cast<float>(extent_.width), static_cast<float>(extent_.height),
            0.0f, 1.0f};
        vkCmdSetViewport(cmd, 0, 1, &viewport);

        VkRect2D scissor{{0, 0}, extent_};
        vkCmdSetScissor(cmd, 0, 1, &scissor);

        if (uiDescDirtyMask_ & (1u << frameIndex)) {
            updateUiDescriptorSet(frameIndex);
            uiDescDirtyMask_ &= ~(1u << frameIndex);
        }

        VkDescriptorSet bindSets[2] = {
            uiDescriptorSets_[frameIndex],
            blockTextures_->set
        };
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                pipelineLayout_->getHandle(), 0, 2, bindSets, 0, nullptr);

        batchQueue.flush(cmd);
    }

    void UiRenderer::setTargetRenderPass(VkRenderPass renderPass) {
        if (renderPass == targetRenderPass_) return;
        targetRenderPass_ = renderPass;

        if (!uiPipeline_) return;

        // The pipeline is only compatible with the pass it was built for, so
        // retire the old one and rebuild against the new pass on next use.
        uint32_t retireSlot = (currentFrameIndex_ + 1) % MAX_FRAMES_IN_FLIGHT;
        RetiredPipeline rp;
        rp.pipeline = std::move(uiPipeline_);
        rp.layout = std::move(pipelineLayout_);
        retiredPipelines_[retireSlot].push_back(std::move(rp));
    }

    void UiRenderer::setFontAtlas(VkImageView imageView, VkSampler sampler) {
        atlasView_ = imageView;
        atlasSampler_ = sampler;
        atlasDirty_ = true;
        uiDescDirtyMask_ |= (1u << MAX_FRAMES_IN_FLIGHT) - 1;
    }

    void UiRenderer::uploadStylePool(const void* data, uint32_t count) {
        if (!stylePoolBuffer_) return;
        uint32_t bytes = std::min(count, MAX_STYLES) * sizeof(GpuStyle);
        stylePoolBuffer_->write(data, 0, bytes);
    }

    void UiRenderer::uploadElementStyles(const void* data, uint32_t firstElement, uint32_t count) {
        if (!elementStylesBuffer_) return;
        uint32_t bytes = std::min(count, MAX_ELEMENTS - firstElement) * sizeof(uint32_t);
        elementStylesBuffer_->write(data, firstElement * sizeof(uint32_t), bytes);
    }

    void UiRenderer::createDescriptorSetLayouts() {
        std::vector<VkDescriptorSetLayoutBinding> uiBindings(5);
        uiBindings[0].binding = 0;
        uiBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        uiBindings[0].descriptorCount = 1;
        uiBindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

        uiBindings[1].binding = 1;
        uiBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        uiBindings[1].descriptorCount = 1;
        uiBindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        uiBindings[2].binding = 2;
        uiBindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        uiBindings[2].descriptorCount = 1;
        uiBindings[2].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

        uiBindings[3].binding = 3;
        uiBindings[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        uiBindings[3].descriptorCount = 1;
        uiBindings[3].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

        // Direct-upload UI textures (RGBA data provided by caller), sampled by RenderMode::UiTexture.
        uiBindings[4].binding = 4;
        uiBindings[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        uiBindings[4].descriptorCount = 1;
        uiBindings[4].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        uiDescriptorSetLayout_ = DescriptorSetLayout::adopt(
            device_, descriptorManager_.createLayout(uiBindings));
    }

    void UiRenderer::createDescriptorPools() {
        std::vector<VkDescriptorPoolSize> uiPoolSizes(5);
        uiPoolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        uiPoolSizes[0].descriptorCount = MAX_FRAMES_IN_FLIGHT;
        uiPoolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        uiPoolSizes[1].descriptorCount = MAX_FRAMES_IN_FLIGHT;
        uiPoolSizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        uiPoolSizes[2].descriptorCount = MAX_FRAMES_IN_FLIGHT;
        uiPoolSizes[3].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        uiPoolSizes[3].descriptorCount = MAX_FRAMES_IN_FLIGHT;
        uiPoolSizes[4].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        uiPoolSizes[4].descriptorCount = MAX_FRAMES_IN_FLIGHT;

        uiDescriptorPool_ = DescriptorPool::adopt(
            device_, descriptorManager_.createPool(uiPoolSizes, MAX_FRAMES_IN_FLIGHT));
    }

    void UiRenderer::allocateDescriptorSets() {
        for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            uiDescriptorSets_[i] = descriptorManager_.allocateSet(
                uiDescriptorPool_->getHandle(), uiDescriptorSetLayout_->getHandle());
        }
    }

    void UiRenderer::createPipeline() {
        VkDescriptorSetLayout setLayouts[2] = {
            uiDescriptorSetLayout_->getHandle(),
            blockTextures_->layout,
        };

        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 2;
        layoutInfo.pSetLayouts = setLayouts;

        pipelineLayout_ = std::make_unique<PipelineLayout>(device_, layoutInfo);

        auto& shaderCache = Engine::Get().getCacheManager().getShaderCache();
        auto& vertCode = shaderCache.get("ui", ShaderStage::Vertex);
        auto& fragCode = shaderCache.get("ui", ShaderStage::Fragment);

        PipelineConfigInfo configInfo{};
        Pipeline::applyDefaultPipelineConfigInfo(configInfo);

        VkVertexInputBindingDescription bindingDesc{};
        bindingDesc.binding = 0;
        bindingDesc.stride = sizeof(UiVertex);
        bindingDesc.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        // pos (loc 0), uv (loc 1), color (loc 2), elementId (loc 3)
        std::vector<VkVertexInputAttributeDescription> attributeDescs(4);
        attributeDescs[0].binding = 0;
        attributeDescs[0].location = 0;
        attributeDescs[0].format = VK_FORMAT_R32G32_SFLOAT;
        attributeDescs[0].offset = static_cast<uint32_t>(offsetof(UiVertex, pos));

        attributeDescs[1].binding = 0;
        attributeDescs[1].location = 1;
        attributeDescs[1].format = VK_FORMAT_R32G32_SFLOAT;
        attributeDescs[1].offset = static_cast<uint32_t>(offsetof(UiVertex, uv));

        attributeDescs[2].binding = 0;
        attributeDescs[2].location = 2;
        attributeDescs[2].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attributeDescs[2].offset = static_cast<uint32_t>(offsetof(UiVertex, color));

        attributeDescs[3].binding = 0;
        attributeDescs[3].location = 3;
        attributeDescs[3].format = VK_FORMAT_R32_UINT;
        attributeDescs[3].offset = static_cast<uint32_t>(offsetof(UiVertex, elementId));

        configInfo.bindingDescriptions = {bindingDesc};
        configInfo.attributeDescriptions = {attributeDescs.begin(), attributeDescs.end()};

        configInfo.blendAttachmentState.blendEnable = VK_TRUE;
        configInfo.blendAttachmentState.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        configInfo.blendAttachmentState.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        configInfo.blendAttachmentState.colorBlendOp = VK_BLEND_OP_ADD;
        configInfo.blendAttachmentState.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        configInfo.blendAttachmentState.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        configInfo.blendAttachmentState.alphaBlendOp = VK_BLEND_OP_ADD;

        configInfo.depthStencilInfo.depthTestEnable = VK_FALSE;
        configInfo.depthStencilInfo.depthWriteEnable = VK_FALSE;

        configInfo.renderPass = targetRenderPass_;
        configInfo.pipelineLayout = pipelineLayout_->getHandle();

        uiPipeline_ = std::make_unique<Pipeline>(device_, vertCode, fragCode, configInfo);
    }

    void UiRenderer::createUniformBuffer() {
        uniformBuffer_ = std::make_unique<Buffer>(
            device_, sizeof(glm::mat4),
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }

    void UiRenderer::updateUniformBuffer() {
        // y grows downwards in UI space, while Vulkan NDC y = -1 is the top
        // framebuffer row, so top/bottom go in ascending order. The old
        // offscreen path had this inverted and undid it in composite.vert;
        // with the UI drawn directly into the world pass there is no flip to
        // compensate for.
        glm::mat4 proj = glm::ortho(
            0.0f, static_cast<float>(extent_.width),
            0.0f, static_cast<float>(extent_.height),
            -1.0f, 1.0f);
        uniformBuffer_->write(&proj, 0, sizeof(glm::mat4));
    }

    void UiRenderer::ensureUiTextureResources() {
        if (uiTextureSampler_ && uiTextureView_ && uiTextureImage_) return;

        // Ensure at least slot 0 exists as a transparent fallback.
        {
            std::lock_guard<std::mutex> lock(uiTextureMutex_);
            if (uiTextureSlots_.empty()) {
                UiTextureSlot fallback;
                fallback.allocated = true;
                fallback.pixels.assign(static_cast<size_t>(UI_TEXTURE_SIZE) * UI_TEXTURE_SIZE * 4, 0);
                uiTextureSlots_.push_back(std::move(fallback));
                uiTexturesDirty_ = true;
            }
            if (!pendingUiTextureUploads_.empty()) {
                for (auto& up : pendingUiTextureUploads_) {
                    if (up.slot < uiTextureSlots_.size() && uiTextureSlots_[up.slot].allocated) {
                        uiTextureSlots_[up.slot].pixels = std::move(up.pixels);
                    }
                }
                pendingUiTextureUploads_.clear();
                uiTexturesDirty_ = true;
            }
            if (uiTexturesDirty_ || !uiTextureImage_) {
                rebuildUiTextureArray();
                uiTexturesDirty_ = false;
            }
        }
        uiDescDirtyMask_ |= (1u << MAX_FRAMES_IN_FLIGHT) - 1;
    }

    void UiRenderer::rebuildUiTextureArray() {
        const uint32_t layerCount = static_cast<uint32_t>(std::max<size_t>(1, uiTextureSlots_.size()));
        std::vector<TextureUploadLayer> layers;
        layers.reserve(layerCount);

        std::vector<unsigned char> fallback(static_cast<size_t>(UI_TEXTURE_SIZE) * UI_TEXTURE_SIZE * 4, 0);
        for (uint32_t i = 0; i < layerCount; ++i) {
            // Keep upload pointers tied to the slot vectors. A conditional
            // between the vector entry and a temporary UiTextureSlot would
            // copy the entry, leaving TextureUploadLayer with a dangling pointer.
            const UiTextureSlot& slot = uiTextureSlots_[i];
            const auto* pixels = (!slot.pixels.empty()) ? slot.pixels.data() : fallback.data();
            layers.push_back(TextureUploadLayer{pixels, static_cast<VkDeviceSize>(UI_TEXTURE_SIZE) * UI_TEXTURE_SIZE * 4});
        }

        TextureUploadInfo info{};
        info.width = UI_TEXTURE_SIZE;
        info.height = UI_TEXTURE_SIZE;
        info.mipLevels = 1;
        info.format = VK_FORMAT_R8G8B8A8_SRGB;

        auto newImage = uploadTexture(device_, info, layers);
        auto newView = std::make_unique<ImageView>(
            device_, newImage->getHandle(), info.format, VK_IMAGE_ASPECT_COLOR_BIT,
            1, 0, VK_IMAGE_VIEW_TYPE_2D_ARRAY, layerCount);
        if (!uiTextureSampler_) {
            VkSamplerCreateInfo samplerInfo{};
            samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
            samplerInfo.magFilter = VK_FILTER_NEAREST;
            samplerInfo.minFilter = VK_FILTER_NEAREST;
            samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            samplerInfo.anisotropyEnable = VK_FALSE;
            samplerInfo.maxAnisotropy = 1.0f;
            samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
            samplerInfo.unnormalizedCoordinates = VK_FALSE;
            samplerInfo.compareEnable = VK_FALSE;
            samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
            uiTextureSampler_ = std::make_unique<Sampler>(device_, samplerInfo);
        }

        if (uiTextureImage_ || uiTextureView_) {
            retiredUiTextures_[currentFrameIndex_].push_back(RetiredUiTexture{std::move(uiTextureImage_), std::move(uiTextureView_)});
        }
        uiTextureImage_ = std::move(newImage);
        uiTextureView_ = std::move(newView);
        uiTextureLayerCount_ = layerCount;
    }

    uint32_t UiRenderer::createUiTexture(const void* rgbaData, uint32_t width, uint32_t height) {
        // Can be called from game thread. We only queue pixel data here; Vulkan upload
        // happens on the render thread during render().
        std::vector<unsigned char> pixels(static_cast<size_t>(UI_TEXTURE_SIZE) * UI_TEXTURE_SIZE * 4, 0);
        const auto* rgba = static_cast<const unsigned char*>(rgbaData);
        if (rgba && width > 0 && height > 0) {
            // Nearest-neighbor resize into fixed UI icon size.
            for (uint32_t y = 0; y < UI_TEXTURE_SIZE; ++y) {
                uint32_t sy = std::min(height - 1, (y * height) / UI_TEXTURE_SIZE);
                for (uint32_t x = 0; x < UI_TEXTURE_SIZE; ++x) {
                    uint32_t sx = std::min(width - 1, (x * width) / UI_TEXTURE_SIZE);
                    const size_t src = (static_cast<size_t>(sy) * width + sx) * 4;
                    const size_t dst = (static_cast<size_t>(y) * UI_TEXTURE_SIZE + x) * 4;
                    std::memcpy(&pixels[dst], rgba + src, 4);
                }
            }
        }

        std::lock_guard<std::mutex> lock(uiTextureMutex_);
        uint32_t slot = 0;
        if (!freeUiTextureSlots_.empty()) {
            slot = freeUiTextureSlots_.back();
            freeUiTextureSlots_.pop_back();
        } else {
            if (uiTextureSlots_.size() >= MAX_UI_TEXTURES) return 0xFFFFFFFFu;
            UiTextureSlot s;
            s.allocated = false;
            s.pixels.assign(static_cast<size_t>(UI_TEXTURE_SIZE) * UI_TEXTURE_SIZE * 4, 0);
            uiTextureSlots_.push_back(std::move(s));
            slot = static_cast<uint32_t>(uiTextureSlots_.size() - 1);
        }
        if (slot >= uiTextureSlots_.size()) return 0xFFFFFFFFu;
        uiTextureSlots_[slot].allocated = true;
        // Keep a transparent placeholder until render thread applies the upload.
        if (uiTextureSlots_[slot].pixels.empty())
            uiTextureSlots_[slot].pixels.assign(static_cast<size_t>(UI_TEXTURE_SIZE) * UI_TEXTURE_SIZE * 4, 0);
        pendingUiTextureUploads_.push_back(PendingUiTextureUpload{slot, std::move(pixels)});
        uiTexturesDirty_ = true;
        return slot;
    }

    bool UiRenderer::updateUiTexture(uint32_t index, const void* rgbaData, uint32_t width, uint32_t height) {
        const auto* rgba = static_cast<const unsigned char*>(rgbaData);
        if (!rgba || width == 0 || height == 0) return false;
        std::vector<unsigned char> pixels(static_cast<size_t>(UI_TEXTURE_SIZE) * UI_TEXTURE_SIZE * 4);
        for (uint32_t y = 0; y < UI_TEXTURE_SIZE; ++y) {
            const uint32_t sy = std::min(height - 1, (y * height) / UI_TEXTURE_SIZE);
            for (uint32_t x = 0; x < UI_TEXTURE_SIZE; ++x) {
                const uint32_t sx = std::min(width - 1, (x * width) / UI_TEXTURE_SIZE);
                const size_t src = (static_cast<size_t>(sy) * width + sx) * 4;
                const size_t dst = (static_cast<size_t>(y) * UI_TEXTURE_SIZE + x) * 4;
                std::memcpy(&pixels[dst], rgba + src, 4);
            }
        }
        std::lock_guard<std::mutex> lock(uiTextureMutex_);
        if (index == 0 || index >= uiTextureSlots_.size() || !uiTextureSlots_[index].allocated) return false;
        pendingUiTextureUploads_.push_back(PendingUiTextureUpload{index, std::move(pixels)});
        uiTexturesDirty_ = true;
        return true;
    }

    void UiRenderer::releaseUiTexture(uint32_t index) {
        std::lock_guard<std::mutex> lock(uiTextureMutex_);
        if (index == 0 || index >= uiTextureSlots_.size()) return;
        if (!uiTextureSlots_[index].allocated) return;
        uiTextureSlots_[index].allocated = false;
        uiTextureSlots_[index].pixels.assign(static_cast<size_t>(UI_TEXTURE_SIZE) * UI_TEXTURE_SIZE * 4, 0);
        // Drop any pending upload for this slot.
        for (auto it = pendingUiTextureUploads_.begin(); it != pendingUiTextureUploads_.end(); ) {
            if (it->slot == index) it = pendingUiTextureUploads_.erase(it);
            else ++it;
        }
        freeUiTextureSlots_.push_back(index);
        uiTexturesDirty_ = true;
    }

    void UiRenderer::updateUiDescriptorSet(uint32_t frameIndex) {
        ensureUiTextureResources();

        // Allocate SSBOs lazily on first descriptor update
        if (!stylePoolBuffer_) {
            stylePoolBuffer_ = std::make_unique<Buffer>(
                device_, MAX_STYLES * sizeof(GpuStyle),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            stylePoolInfo_.buffer = stylePoolBuffer_->getHandle();
            stylePoolInfo_.offset = 0;
            stylePoolInfo_.range = MAX_STYLES * sizeof(GpuStyle);
        }
        if (!elementStylesBuffer_) {
            elementStylesBuffer_ = std::make_unique<Buffer>(
                device_, MAX_ELEMENTS * sizeof(uint32_t),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            elementStylesInfo_.buffer = elementStylesBuffer_->getHandle();
            elementStylesInfo_.offset = 0;
            elementStylesInfo_.range = MAX_ELEMENTS * sizeof(uint32_t);
        }

        // Write UBO binding (0)
        VkDescriptorBufferInfo uboBufferInfo{};
        uboBufferInfo.buffer = uniformBuffer_->getHandle();
        uboBufferInfo.offset = 0;
        uboBufferInfo.range = sizeof(glm::mat4);

        VkWriteDescriptorSet uboWrite{};
        uboWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        uboWrite.dstSet = uiDescriptorSets_[frameIndex];
        uboWrite.dstBinding = 0;
        uboWrite.descriptorCount = 1;
        uboWrite.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        uboWrite.pBufferInfo = &uboBufferInfo;

        // Write font atlas binding (1) — only if atlas is ready
        VkDescriptorImageInfo fontImageInfo{};
        fontImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        fontImageInfo.imageView = atlasView_;
        fontImageInfo.sampler = atlasSampler_;

        VkWriteDescriptorSet fontWrite{};
        fontWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        fontWrite.dstSet = uiDescriptorSets_[frameIndex];
        fontWrite.dstBinding = 1;
        fontWrite.descriptorCount = 1;
        fontWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        fontWrite.pImageInfo = &fontImageInfo;

        // Write stylePool SSBO binding (2)
        VkWriteDescriptorSet poolWrite{};
        poolWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        poolWrite.dstSet = uiDescriptorSets_[frameIndex];
        poolWrite.dstBinding = 2;
        poolWrite.descriptorCount = 1;
        poolWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        poolWrite.pBufferInfo = &stylePoolInfo_;

        // Write elementStyles SSBO binding (3)
        VkWriteDescriptorSet elemWrite{};
        elemWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        elemWrite.dstSet = uiDescriptorSets_[frameIndex];
        elemWrite.dstBinding = 3;
        elemWrite.descriptorCount = 1;
        elemWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        elemWrite.pBufferInfo = &elementStylesInfo_;

        // Write direct UI texture array binding (4)
        VkDescriptorImageInfo uiTexImageInfo{};
        uiTexImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        uiTexImageInfo.imageView = uiTextureView_ ? uiTextureView_->getHandle() : VK_NULL_HANDLE;
        uiTexImageInfo.sampler = uiTextureSampler_ ? uiTextureSampler_->getHandle() : VK_NULL_HANDLE;

        VkWriteDescriptorSet uiTexWrite{};
        uiTexWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        uiTexWrite.dstSet = uiDescriptorSets_[frameIndex];
        uiTexWrite.dstBinding = 4;
        uiTexWrite.descriptorCount = 1;
        uiTexWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        uiTexWrite.pImageInfo = &uiTexImageInfo;

        // Collect all writes. Block textures are not written here: the UI binds
        // TextureCacheManager's block-texture set as set 1.
        VkWriteDescriptorSet writes[5];
        uint32_t writeCount = 0;
        writes[writeCount++] = uboWrite;
        if (atlasView_ != VK_NULL_HANDLE) writes[writeCount++] = fontWrite;
        writes[writeCount++] = poolWrite;
        writes[writeCount++] = elemWrite;
        if (uiTexImageInfo.imageView != VK_NULL_HANDLE && uiTexImageInfo.sampler != VK_NULL_HANDLE) {
            writes[writeCount++] = uiTexWrite;
        }

        descriptorManager_.updateDescriptorSets(
            std::vector<VkWriteDescriptorSet>(writes, writes + writeCount));
    }

} // namespace kc::engine
