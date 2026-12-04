#pragma once
#include "engine/Renderer/FrameScene.hpp"
#include "engine/Core/World/Chunk.hpp"
#include "engine/Vulkan/Device.hpp"
#include "engine/Vulkan/Pipeline.hpp"
#include "engine/Vulkan/PipelineLayout.hpp"
#include "engine/Vulkan/Buffer.hpp"
#include "engine/Vulkan/TextureCache.hpp"

namespace kc::engine {
    class WorldRenderer {
    public:
        WorldRenderer() = default;
        ~WorldRenderer();

        void init(Device& device, TextureCache& textureCache, VkRenderPass renderPass);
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
        TextureCache* textureCache_ = nullptr;
        VkRenderPass renderPass_ = VK_NULL_HANDLE;
        std::unique_ptr<PipelineLayout> pipelineLayout_;
        std::unique_ptr<Pipeline> pipeline_;
        std::unique_ptr<Pipeline> transparentPipeline_;

        std::unique_ptr<Pipeline> highlightPipeline_;
        std::unique_ptr<Buffer> highlightVertexBuffer_;

        bool lastDisableTextures_ = false;
    };
}
