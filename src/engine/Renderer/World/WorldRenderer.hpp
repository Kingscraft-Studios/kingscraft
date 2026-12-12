#pragma once
#include "engine/Renderer/Frame/FrameScene.hpp"
#include "engine/Core/World/Chunk/Chunk.hpp"
#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Pipeline/Pipeline.hpp"
#include "engine/Renderer/Vulkan/Pipeline/PipelineLayout.hpp"
#include "engine/Renderer/Vulkan/Memory/Buffer.hpp"
#include "engine/Renderer/Texture/TextureCacheManager.hpp"

namespace kc::engine {
    class WorldRenderer {
    public:
        WorldRenderer() = default;
        ~WorldRenderer();

        void init(Device& device, TextureCacheManager& textureCacheManager, VkRenderPass renderPass);
        void cleanup();

        void render(VkCommandBuffer cmd, const glm::mat4& viewProj,
                    const FrameScene& scene, VkQueryPool tsPool, uint32_t opaqueEndQuery);

        void createPipelineLayout();
        void createPipeline(bool disableTextures);
        void createTransparentPipeline(bool disableTextures);
        void createHighlightPipeline();

        void onRenderPassChanged(VkRenderPass renderPass);

    private:
        void drawChunk(VkCommandBuffer cmd, uint64_t chunkKey);
        void drawTransparentChunk(VkCommandBuffer cmd, uint64_t chunkKey);
        void drawHighlight(VkCommandBuffer cmd, const glm::mat4& viewProj, const FrameScene& scene);

        Device* device_ = nullptr;
        TextureCacheManager* textureCacheManager_ = nullptr;
        VkRenderPass renderPass_ = VK_NULL_HANDLE;
        std::unique_ptr<PipelineLayout> pipelineLayout_;
        std::unique_ptr<Pipeline> pipeline_;
        std::unique_ptr<Pipeline> transparentPipeline_;

        std::unique_ptr<Pipeline> highlightPipeline_;
        std::unique_ptr<Buffer> highlightVertexBuffer_;

        bool lastDisableTextures_ = false;
    };
}
