#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Targets/Swapchain.hpp"
#include "engine/Renderer/Vulkan/Sync/SyncObjects.hpp"
#include "engine/Renderer/Vulkan/Targets/FramebufferManager.hpp"
#include "engine/Renderer/Vulkan/Targets/RenderPass.hpp"
#include "engine/Renderer/Vulkan/Memory/Image.hpp"
#include "engine/Renderer/Vulkan/Memory/ImageView.hpp"
#include "engine/Renderer/Vulkan/Targets/Framebuffer.hpp"
#include "engine/Renderer/Vulkan/Core/QueryPool.hpp"
#include "engine/Renderer/Vulkan/Core/CommandPool.hpp"
#include <memory>
#include <vector>
#include <functional>
#include <array>

#include "engine/Renderer/Frame/FrameScene.hpp"

namespace kc::engine {

struct RenderPassBegin {
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkRect2D renderArea{};
    VkViewport viewport{};
    VkRect2D scissor{};

    std::array<VkClearValue, 2> clearValues{};
    uint32_t clearCount = 0;
};

    struct RenderTarget {
        VkRenderPass renderPass;
        VkFramebuffer framebuffer;
        std::array<VkClearValue, 2> clearValues;
        uint32_t clearCount;
    };

class RenderEngine {
public:
    static constexpr uint32_t QUERIES_PER_FRAME = 6;
    static constexpr uint32_t PIPELINE_STATS_PER_FRAME = 1;

    enum GpuTsSlot : uint32_t {
        TS_FRAME_START = 0,
        TS_WORLD_START = 1,
        TS_OPAQUE_END  = 2,
        TS_SCENE_END   = 3,
        TS_WORLD_END   = 4,
        TS_FRAME_END   = 5,
    };

    enum PipeStatsIdx : uint32_t {
        STAT_IA_VERTICES    = 0,
        STAT_IA_PRIMITIVES  = 1,
        STAT_VS_INVOCATIONS = 2,
        STAT_CLIP_INVOC     = 3,
        STAT_CLIP_PRIMS     = 4,
        STAT_FS_INVOCATIONS = 5,
        STAT_COUNT          = 6,
    };

    RenderEngine(Device& device, VkExtent2D initialExtent);
    ~RenderEngine();

    RenderEngine(const RenderEngine&) = delete;
    RenderEngine& operator=(const RenderEngine&) = delete;

    void recreateSwapChain(VkExtent2D newExtent);

    bool beginFrame();
    void executeRenderPass(
        const RenderPassBegin& passBegin,
        const std::function<void(VkCommandBuffer)>& drawCommands);
    bool endFrame();

    VkCommandBuffer getActiveCommandBuffer() const { return commandBuffers_[currentImageIndex_]; }
    VkExtent2D getExtent() const { return swapchain_->getSwapChainExtent(); }
    VkFramebuffer getCurrentFramebuffer() const { return framebufferManager_->getFramebuffer(currentImageIndex_); }
    uint32_t getCurrentImageIndex() const { return currentImageIndex_; }
    Device& getDevice() { return device_; }

    VkFormat getSwapChainImageFormat() const { return swapchain_->getSwapChainImageFormat(); }
    uint32_t getSwapChainImageCount() const { return static_cast<uint32_t>(swapchain_->imageCount()); }
    std::vector<VkImageView> getSwapChainImageViews() const { return swapchain_->getImageViews(); }
    SwapChain& getSwapChain() { return *swapchain_; }

    VkRenderPass getRenderPass() const { return presentRenderPass_->getHandle(); }
    uint32_t getFrameIndex() const { return currentFrame_; }

    VkRenderPass getWorldRenderPass() const { return worldRenderPass_->getHandle(); }
    VkFramebuffer getWorldFramebuffer(uint32_t imageIndex) const { return worldFramebuffers_[imageIndex]->getHandle(); }
    VkFormat getDepthFormat() const { return depthFormat_; }

    double getGpuFrameTimeMs() const { return gpuFrameTimeMs_; }
    double getWorldGpuMs() const { return worldGpuMs_; }
    double getUiGpuMs() const { return uiGpuMs_; }
    double getCmdRecordMs() const { return cmdRecordMs_; }

    uint64_t getPipelineStat(PipeStatsIdx idx) const { return pipelineStats_[idx]; }
    double getMemBandwidthGBs() const { return memBandwidthGBs_; }
    double getOverdraw() const { return overdraw_; }
    double getCIdleMs() const { return cIdleMs_; }
    double getPresentMs() const { return presentMs_; }
    double getOpaqueGpuMs() const { return opaqueGpuMs_; }
    double getTransparentGpuMs() const { return transparentGpuMs_; }
    double getTerrainGpuMs() const { return terrainGpuMs_; }

    // GPU timestamp/pipeline-stat queries are only needed while the debug
    // overlay or a profiler capture is active. Keeping them off during normal
    // play avoids per-frame query resets, writes, and readbacks.
    void setProfilingQueriesEnabled(bool enabled) { profilingQueriesEnabled_ = enabled; }
    bool profilingQueriesEnabled() const { return profilingQueriesEnabled_; }

    VkQueryPool getGpuQueryPool() const {
        return profilingQueriesEnabled_ && gpuQueryPool_ ? gpuQueryPool_->getHandle() : VK_NULL_HANDLE;
    }
    VkQueryPool getPipelineStatsPool() const {
        return profilingQueriesEnabled_ && pipelineStatsPool_ ? pipelineStatsPool_->getHandle() : VK_NULL_HANDLE;
    }

    RenderTarget buildRenderTarget(const FrameScene& scene) const {
        // Keyed on the screen's chosen background, NOT on renderTerrain. The
        // world screen used to fall through to the dim menu target whenever the
        // culling pass produced zero visible chunks, which flashed flat grey over
        // the whole screen mid-gameplay. A screen now has to ask for MenuDim.
        if (scene.background == WorldBackground::Sky) {
            return {
                .renderPass = worldRenderPass_->getHandle(),
                .framebuffer = worldFramebuffers_[currentImageIndex_]->getHandle(),
                .clearValues = {
                    VkClearValue{
                        .color = {{0.4f, 0.6f, 0.9f, 1.0f}}
                    },
                    VkClearValue{
                        .depthStencil = {1.0f, 0}
                    }
                },
                .clearCount = 2
            };
        }

        return {
            .renderPass = presentRenderPass_->getHandle(),
            .framebuffer = framebufferManager_->getFramebuffer(currentImageIndex_),
            .clearValues = {
                VkClearValue{
                    .color = {{0.1f, 0.1f, 0.1f, 1.0f}}
                }
            },
            .clearCount = 1
        };
    }

private:
    void createCommandBuffers();
    void createWorldResources();
    void destroyWorldResources();
    void createQueryPool();
    void createPipelineStatsPool();

    Device& device_;
    VkExtent2D extent_;
    std::unique_ptr<SwapChain> swapchain_;
    std::unique_ptr<SyncObjects> syncObjects_;
    std::unique_ptr<FramebufferManager> framebufferManager_;
    std::unique_ptr<RenderPass> presentRenderPass_;

    VkFormat depthFormat_ = VK_FORMAT_UNDEFINED;
    std::unique_ptr<RenderPass> worldRenderPass_;
    std::vector<std::unique_ptr<Image>> depthImages_;
    std::vector<std::unique_ptr<ImageView>> depthImageViews_;
    std::vector<std::unique_ptr<Framebuffer>> worldFramebuffers_;

    std::vector<VkCommandBuffer> commandBuffers_;
    std::vector<VkFence> imagesInFlight_;
    uint32_t currentFrame_ = 0;
    uint32_t currentImageIndex_ = 0;

    std::unique_ptr<QueryPool> gpuQueryPool_;
    double timestampPeriod_ = 1.0;

    std::unique_ptr<QueryPool> pipelineStatsPool_;
    bool profilingQueriesEnabled_ = false;

    std::unique_ptr<CommandPool> commandPool_;

    double gpuFrameTimeMs_ = 0.0;
    double worldGpuMs_ = 0.0;
    double uiGpuMs_ = 0.0;
    double cmdRecordMs_ = 0.0;
    double opaqueGpuMs_ = 0.0;
    double transparentGpuMs_ = 0.0;
    double terrainGpuMs_ = 0.0;
    double presentMs_ = 0.0;

    std::array<uint64_t, STAT_COUNT> pipelineStats_{};

    double memBandwidthGBs_ = 0.0;
    double overdraw_ = 0.0;
    double cIdleMs_ = 0.0;
};

} // namespace kc::engine
