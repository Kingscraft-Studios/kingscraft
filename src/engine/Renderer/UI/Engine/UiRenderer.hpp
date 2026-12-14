#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Descriptor/DescriptorManager.hpp"
#include "engine/Renderer/Vulkan/Memory/Buffer.hpp"
#include "engine/Renderer/Vulkan/Memory/Image.hpp"
#include "engine/Renderer/Vulkan/Memory/ImageView.hpp"
#include "engine/Renderer/Texture/Sampler.hpp"
#include "engine/Renderer/Vulkan/Pipeline/Pipeline.hpp"
#include "engine/Renderer/Vulkan/Pipeline/PipelineLayout.hpp"
#include "engine/Renderer/Texture/TextureCacheManager.hpp"
#include "engine/Renderer/Vulkan/Descriptor/DescriptorSetLayout.hpp"
#include "engine/Renderer/Vulkan/Descriptor/DescriptorPool.hpp"
#include "engine/Renderer/UI/Engine/UiBatchQueue.hpp"
#include "engine/Renderer/UI/Engine/UiStyle.hpp"
#include "engine/Core/Config/Constants.hpp"
#include <array>
#include <memory>
#include <glm/glm.hpp>
#include <cstdint>
#include <mutex>
#include <vector>

namespace kc::engine {

    class UiRenderer {
    public:
        static constexpr uint32_t MAX_STYLES = 64;
        static constexpr uint32_t MAX_ELEMENTS = 1024;
        static constexpr uint32_t MAX_UI_TEXTURES = 64;
        static constexpr uint32_t UI_TEXTURE_SIZE = 64;

        UiRenderer(Device& device, DescriptorManager& descriptorManager,
                   const TextureBinding& blockTextures, VkExtent2D extent);
        ~UiRenderer();

        UiRenderer(const UiRenderer&) = delete;
        UiRenderer& operator=(const UiRenderer&) = delete;

        void init();
        void shutdown();
        void resize(VkExtent2D extent);

        // Draws the batched UI straight into the currently bound render pass
        // (the world/menu target). No offscreen image, no fullscreen composite.
        void render(VkCommandBuffer cmd, UiBatchQueue& batchQueue, uint32_t frameIndex);
        void setTargetRenderPass(VkRenderPass renderPass);

        void setFontAtlas(VkImageView imageView, VkSampler sampler);
        bool hasFontAtlas() const { return atlasView_ != VK_NULL_HANDLE; }

        void uploadStylePool(const void* data, uint32_t count);
        void uploadElementStyles(const void* data, uint32_t firstElement, uint32_t count);

        // Direct UI textures (RGBA data uploaded by caller). Used by RenderMode::UiTexture.
        // Safe to call from game thread: reserves a slot and queues pixels; actual Vulkan
        // upload happens on the render thread during render().
        uint32_t createUiTexture(const void* rgba, uint32_t width, uint32_t height);
        bool updateUiTexture(uint32_t index, const void* rgba, uint32_t width, uint32_t height);
        void releaseUiTexture(uint32_t index);

    private:
        struct UiTextureArray;

        void createPipeline();
        void createDescriptorSetLayouts();
        void createDescriptorPools();
        void allocateDescriptorSets();
        void createUniformBuffer();
        void updateUniformBuffer();
        void updateUiDescriptorSet(uint32_t frameIndex);
        void ensureUiTextureResources();
        void rebuildUiTextureArray();

        Device& device_;
        DescriptorManager& descriptorManager_;
        const TextureBinding* blockTextures_ = nullptr;
        VkExtent2D extent_;
        bool initialized_ = false;

        // Render pass the UI pipeline is built against. The pipeline is created
        // lazily on first use and rebuilt whenever the target pass changes.
        VkRenderPass targetRenderPass_ = VK_NULL_HANDLE;

        // Pipelines
        std::unique_ptr<Pipeline> uiPipeline_;
        std::unique_ptr<PipelineLayout> pipelineLayout_;

        // Descriptor set layouts
        std::unique_ptr<DescriptorSetLayout> uiDescriptorSetLayout_;

        // Descriptor pools
        std::unique_ptr<DescriptorPool> uiDescriptorPool_;

        // Descriptor sets (per frame-in-flight)
        std::array<VkDescriptorSet, MAX_FRAMES_IN_FLIGHT> uiDescriptorSets_{};

        // Uniform buffer (binding 0)
        std::unique_ptr<Buffer> uniformBuffer_;

        // Font atlas (binding 1)
        VkImageView atlasView_ = VK_NULL_HANDLE;
        VkSampler atlasSampler_ = VK_NULL_HANDLE;
        bool atlasDirty_ = false;
        uint32_t uiDescDirtyMask_ = 0;

        // Direct UI textures (binding 4) - RGBA data uploaded by caller.
        struct UiTextureSlot {
            std::vector<unsigned char> pixels; // RGBA, UI_TEXTURE_SIZE^2
            bool allocated = false;
        };
        std::vector<UiTextureSlot> uiTextureSlots_;
        std::vector<uint32_t> freeUiTextureSlots_;
        struct PendingUiTextureUpload {
            uint32_t slot = 0;
            std::vector<unsigned char> pixels;
        };
        std::vector<PendingUiTextureUpload> pendingUiTextureUploads_;
        bool uiTexturesDirty_ = false;
        uint32_t uiTextureLayerCount_ = 1;
        std::unique_ptr<Image> uiTextureImage_;
        std::unique_ptr<ImageView> uiTextureView_;
        std::unique_ptr<Sampler> uiTextureSampler_;

        struct RetiredUiTexture {
            std::unique_ptr<Image> image;
            std::unique_ptr<ImageView> view;
        };
        std::array<std::vector<RetiredUiTexture>, MAX_FRAMES_IN_FLIGHT> retiredUiTextures_;
        std::mutex uiTextureMutex_;

        // Deferred pipeline retirement
        struct RetiredPipeline {
            std::unique_ptr<Pipeline> pipeline;
            std::unique_ptr<PipelineLayout> layout;
        };
        std::array<std::vector<RetiredPipeline>, MAX_FRAMES_IN_FLIGHT> retiredPipelines_;
        uint32_t currentFrameIndex_ = 0;

        // Style pool SSBO (binding 2) — stores GpuStyle entries
        std::unique_ptr<Buffer> stylePoolBuffer_;
        VkDescriptorBufferInfo stylePoolInfo_{};

        // Element→style index SSBO (binding 3) — maps elementId to styleIndex
        std::unique_ptr<Buffer> elementStylesBuffer_;
        VkDescriptorBufferInfo elementStylesInfo_{};
    };

} // namespace kc::engine
