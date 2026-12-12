#include "engine/Renderer/World/WorldRenderer.hpp"

#include <array>

#include "engine/Renderer/World/GpuChunkData.hpp"
#include "engine/Renderer/Frame/FrameScene.hpp"
#include "engine/Core/Config/RendererSettings.hpp"
#include "engine/Threads/RenderThread.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Threads/Engine.hpp"

namespace kc::engine {
    struct TerrainPushConstants {
        glm::mat4 viewProj;     // 64 bytes
        glm::vec4 chunkOrigin;  // 16 bytes
    };

    struct HighlightPushConstants {
        glm::mat4 viewProj;     // 64 bytes
    };

    static constexpr uint32_t HIGHLIGHT_VERTEX_COUNT = 24;

    WorldRenderer::~WorldRenderer() {
        cleanup();
    }

    void WorldRenderer::init(Device &device, TextureCacheManager &textureCacheManager, VkRenderPass renderPass) {
        device_ = &device;
        textureCacheManager_ = &textureCacheManager;
        renderPass_ = renderPass;
        createPipelineLayout();
        createPipeline(RendererSettings::get().disableTextures);
        createTransparentPipeline(RendererSettings::get().disableTextures);
        createHighlightPipeline();
    }

    void WorldRenderer::cleanup() {
        highlightPipeline_.reset();
        highlightVertexBuffer_.reset();
        transparentPipeline_.reset();
        pipeline_.reset();
        pipelineLayout_.reset();
    }

    void WorldRenderer::createPipelineLayout() {
        VkPushConstantRange pushConstantRange{};
        // viewProj + chunkOrigin are read in the vertex stage only; the terrain
        // and transparent fragment shaders take no push constants any more.
        pushConstantRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pushConstantRange.offset = 0;
        pushConstantRange.size = sizeof(TerrainPushConstants);

        VkDescriptorSetLayout texLayout = textureCacheManager_->getLayout();

        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pushConstantRange;
        layoutInfo.setLayoutCount = (texLayout != VK_NULL_HANDLE) ? 1 : 0;
        layoutInfo.pSetLayouts = (texLayout != VK_NULL_HANDLE) ? &texLayout : nullptr;

        pipelineLayout_ = std::make_unique<PipelineLayout>(*device_, layoutInfo);
    }

    void WorldRenderer::createPipeline(bool disableTextures) {
        auto& shaderCache = Engine::Get().getCacheManager().getShaderCache();
        auto& vertShaderCode = shaderCache.get("terrain", ShaderStage::Vertex);
        auto& fragShaderCode = shaderCache.get("terrain", ShaderStage::Fragment);

        PipelineConfigInfo configInfo{};
        Pipeline::applyDefaultPipelineConfigInfo(configInfo);
        configInfo.rasterizationInfo.cullMode = VK_CULL_MODE_BACK_BIT;

        VkSpecializationMapEntry entry{};
        entry.constantID = 0;
        entry.offset = 0;
        entry.size = sizeof(uint32_t);
        configInfo.specMapEntries = {entry};
        uint32_t specValue = disableTextures ? 1 : 0;
        configInfo.specData = {specValue};

        auto bindingDesc = ChunkVertex::getBindingDescription();
        auto attributeDescs = ChunkVertex::getAttributeDescriptions();
        configInfo.bindingDescriptions = {bindingDesc};
        configInfo.attributeDescriptions = {attributeDescs.begin(), attributeDescs.end()};

        configInfo.renderPass = renderPass_;
        configInfo.pipelineLayout = pipelineLayout_->getHandle();

        pipeline_ = std::make_unique<Pipeline>(*device_, vertShaderCode, fragShaderCode, configInfo);
    }

    void WorldRenderer::createHighlightPipeline() {
        auto& shaderCache = Engine::Get().getCacheManager().getShaderCache();
        auto& vertShaderCode = shaderCache.get("highlight", ShaderStage::Vertex);
        auto& fragShaderCode = shaderCache.get("highlight", ShaderStage::Fragment);

        PipelineConfigInfo configInfo{};
        Pipeline::applyDefaultPipelineConfigInfo(configInfo);
        configInfo.inputAssemblyInfo.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
        configInfo.rasterizationInfo.cullMode = VK_CULL_MODE_NONE;
        configInfo.depthStencilInfo.depthTestEnable = VK_TRUE;
        configInfo.depthStencilInfo.depthWriteEnable = VK_FALSE;
        configInfo.renderPass = renderPass_;
        configInfo.pipelineLayout = pipelineLayout_->getHandle();

        VkVertexInputBindingDescription bindingDesc{};
        bindingDesc.binding = 0;
        bindingDesc.stride = sizeof(glm::vec3);
        bindingDesc.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        VkVertexInputAttributeDescription attrDesc{};
        attrDesc.binding = 0;
        attrDesc.location = 0;
        attrDesc.format = VK_FORMAT_R32G32B32_SFLOAT;
        attrDesc.offset = 0;

        configInfo.bindingDescriptions = {bindingDesc};
        configInfo.attributeDescriptions = {attrDesc};

        highlightPipeline_ = std::make_unique<Pipeline>(*device_, vertShaderCode, fragShaderCode, configInfo);
        highlightVertexBuffer_ = std::make_unique<Buffer>(*device_,
            sizeof(glm::vec3) * HIGHLIGHT_VERTEX_COUNT,
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }

    void WorldRenderer::createTransparentPipeline(bool disableTextures) {
        auto& shaderCache = Engine::Get().getCacheManager().getShaderCache();
        auto& vertShaderCode = shaderCache.get("terrain", ShaderStage::Vertex);
        auto& fragShaderCode = shaderCache.get("transparent", ShaderStage::Fragment);

        PipelineConfigInfo configInfo{};
        Pipeline::applyDefaultPipelineConfigInfo(configInfo);

        // Transparent pass: alpha-blended (60% from transparent.frag), depth
        // test on, depth write off so water/glass composite over the opaque
        // pass instead of occluding it.
        configInfo.blendAttachmentState.blendEnable = VK_TRUE;
        configInfo.blendAttachmentState.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        configInfo.blendAttachmentState.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        configInfo.blendAttachmentState.colorBlendOp = VK_BLEND_OP_ADD;
        configInfo.blendAttachmentState.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        configInfo.blendAttachmentState.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        configInfo.blendAttachmentState.alphaBlendOp = VK_BLEND_OP_ADD;
        configInfo.depthStencilInfo.depthTestEnable = VK_TRUE;
        configInfo.depthStencilInfo.depthWriteEnable = VK_FALSE;
        configInfo.depthStencilInfo.depthCompareOp = VK_COMPARE_OP_LESS;

        VkSpecializationMapEntry entry{};
        entry.constantID = 0;
        entry.offset = 0;
        entry.size = sizeof(uint32_t);
        configInfo.specMapEntries = {entry};
        uint32_t specValue = disableTextures ? 1 : 0;
        configInfo.specData = {specValue};

        auto bindingDesc = ChunkVertex::getBindingDescription();
        auto attributeDescs = ChunkVertex::getAttributeDescriptions();
        configInfo.bindingDescriptions = {bindingDesc};
        configInfo.attributeDescriptions = {attributeDescs.begin(), attributeDescs.end()};

        configInfo.renderPass = renderPass_;
        configInfo.pipelineLayout = pipelineLayout_->getHandle();

        transparentPipeline_ = std::make_unique<Pipeline>(*device_, vertShaderCode, fragShaderCode, configInfo);
    }

    void WorldRenderer::render(VkCommandBuffer cmd, const glm::mat4 &viewProj,
                               const FrameScene& scene, VkQueryPool tsPool, uint32_t opaqueEndQuery) {
        if (!pipeline_) return;

        bool currentDisableTextures = RendererSettings::get().disableTextures;
        if (currentDisableTextures != lastDisableTextures_) {
            lastDisableTextures_ = currentDisableTextures;
            pipeline_.reset();
            createPipeline(currentDisableTextures);
            transparentPipeline_.reset();
            createTransparentPipeline(currentDisableTextures);
        }

        pipeline_->bind(cmd);

        if (textureCacheManager_) {
            VkDescriptorSet texSet = textureCacheManager_->getDescriptorSet();
            if (texSet != VK_NULL_HANDLE) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                        pipelineLayout_->getHandle(), 0, 1, &texSet, 0, nullptr);
            }
        }

        TerrainPushConstants pc{};
        pc.viewProj = viewProj;

        // Only chunkOrigin changes per chunk, so the rest is written once.
        const VkShaderStageFlags terrainStages = VK_SHADER_STAGE_VERTEX_BIT;

        for (const TerrainDraw& draw : scene.terrain.draws) {
            pc.chunkOrigin = glm::vec4(draw.worldOrigin, 0.0f);
            vkCmdPushConstants(cmd, pipelineLayout_->getHandle(), terrainStages, 0, sizeof(TerrainPushConstants), &pc);
            drawChunk(cmd, draw.chunkKey);
        }

        // End of the opaque pass. BOTTOM_OF_PIPE drains prior work, so the
        // split is a little pessimistic for the opaque span, but the World
        // total stays comparable with earlier captures.
        if (tsPool != VK_NULL_HANDLE) {
            vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                                tsPool, opaqueEndQuery);
        }

        // Opaque pass is fully drawn. Now the transparent pass (water/glass):
        // farthest-first for correct back-to-front alpha blending. The draw
        // list is sorted nearest-first, so iterate it in reverse.
        if (transparentPipeline_) {
            transparentPipeline_->bind(cmd);
            if (textureCacheManager_) {
                VkDescriptorSet texSet = textureCacheManager_->getDescriptorSet();
                if (texSet != VK_NULL_HANDLE) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                            pipelineLayout_->getHandle(), 0, 1, &texSet, 0, nullptr);
                }
            }
            for (auto it = scene.terrain.draws.rbegin(); it != scene.terrain.draws.rend(); ++it) {
                pc.chunkOrigin = glm::vec4(it->worldOrigin, 0.0f);
                vkCmdPushConstants(cmd, pipelineLayout_->getHandle(), terrainStages, 0, sizeof(TerrainPushConstants), &pc);
                drawTransparentChunk(cmd, it->chunkKey);
            }
        }

        drawHighlight(cmd, viewProj, scene);
    }

    void WorldRenderer::drawTransparentChunk(VkCommandBuffer cmd, uint64_t chunkKey) {
        const GpuChunkData* data = Runtime::get().renderThread->getChunkUploader().getChunkData(chunkKey);

        if (!data || !data->transparentVertexBuffer || !data->transparentIndexBuffer) return;
        if (data->uploadFence && data->uploadFence->status() != VK_SUCCESS)
            return;

        VkBuffer vb = data->transparentVertexBuffer->getHandle();
        VkBuffer ib = data->transparentIndexBuffer->getHandle();
        uint32_t count = data->transparentIndexCount;

        VkBuffer bufs[] = {vb};
        VkDeviceSize offset[] = {0};

        vkCmdBindVertexBuffers(cmd, 0, 1, bufs, offset);
        vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT16);

        vkCmdDrawIndexed(cmd, count, 1, 0, 0, 0);
    }

    void WorldRenderer::drawChunk(VkCommandBuffer cmd, uint64_t chunkKey) {
        const GpuChunkData* data = Runtime::get().renderThread->getChunkUploader().getChunkData(chunkKey);

        if (!data || !data->vertexBuffer || !data->indexBuffer) return;
        // The buffers are allocated before the async upload fence signals, so the
        // handles can exist while the GPU is still copying into them. Wait until
        // the upload fence is signaled before issuing drawIndexed to avoid drawing
        // un-arrived data. Once signaled the fence stays signaled for this chunk's
        // lifetime (created unsignaled, never reset), so this is safe to check each frame.
        if (data->uploadFence && data->uploadFence->status() != VK_SUCCESS)
            return;

        VkBuffer vb;
        VkBuffer ib;
        uint32_t count;

        vb = data->vertexBuffer->getHandle();
        ib = data->indexBuffer->getHandle();
        count = data->indexCount;

        VkBuffer bufs[] = {vb};
        VkDeviceSize offset[] = {0};

        vkCmdBindVertexBuffers(cmd, 0, 1, bufs, offset);
        vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT16);

        vkCmdDrawIndexed(cmd, count, 1, 0, 0, 0);
    }

    void WorldRenderer::drawHighlight(VkCommandBuffer cmd, const glm::mat4 &viewProj, const FrameScene& scene) {
        if (!highlightPipeline_ || !highlightVertexBuffer_ || !scene.highlight.enabled) return;

        const float x = scene.highlight.position.x;
        const float y = scene.highlight.position.y;
        const float z = scene.highlight.position.z;

        std::array<glm::vec3, 8> corners = {
            glm::vec3{x,     y,     z},
            glm::vec3{x + 1, y,     z},
            glm::vec3{x + 1, y + 1, z},
            glm::vec3{x,     y + 1, z},
            glm::vec3{x,     y,     z + 1},
            glm::vec3{x + 1, y,     z + 1},
            glm::vec3{x + 1, y + 1, z + 1},
            glm::vec3{x,     y + 1, z + 1},
        };

        const uint32_t edgePairs[12][2] = {
            {0, 1}, {1, 2}, {2, 3}, {3, 0},
            {4, 5}, {5, 6}, {6, 7}, {7, 4},
            {0, 4}, {1, 5}, {2, 6}, {3, 7},
        };

        std::array<glm::vec3, HIGHLIGHT_VERTEX_COUNT> verts{};
        for (uint32_t i = 0; i < 12; ++i) {
            verts[i * 2]     = corners[edgePairs[i][0]];
            verts[i * 2 + 1] = corners[edgePairs[i][1]];
        }

        highlightVertexBuffer_->write(verts.data(), 0, sizeof(verts));

        highlightPipeline_->bind(cmd);

        HighlightPushConstants pc{};
        pc.viewProj = viewProj;
        vkCmdPushConstants(cmd, pipelineLayout_->getHandle(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(HighlightPushConstants), &pc);

        VkBuffer vb = highlightVertexBuffer_->getHandle();
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &offset);
        vkCmdDraw(cmd, HIGHLIGHT_VERTEX_COUNT, 1, 0, 0);
    }

    void WorldRenderer::onRenderPassChanged(VkRenderPass renderPass) {
        renderPass_ = renderPass;
        pipeline_.reset();
        createPipeline(RendererSettings::get().disableTextures);
        transparentPipeline_.reset();
        createTransparentPipeline(RendererSettings::get().disableTextures);
        highlightPipeline_.reset();
        createHighlightPipeline();
    }
}
