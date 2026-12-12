#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Descriptor/DescriptorManager.hpp"
#include "engine/Renderer/Texture/TextureCacheManager.hpp"
#include "engine/Renderer/UI/UiWrapper.hpp"
#include "engine/Renderer/Frame/RenderEngine.hpp"
#include "engine/Renderer/PostProcessing/PostProcessing.hpp"
#include "engine/Renderer/UI/Debug/ProfilingCapture.hpp"
#include <memory>

#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Observability/Metrics/MetricsTypes.hpp"
#include "engine/Renderer/World/ChunkUploader.hpp"
#include "engine/Renderer/World/WorldRenderer.hpp"
#include "engine/Threads/InputThread.hpp"
#include "engine/Util/TimeUtil.hpp"
#include <memory>

namespace kc::engine {
    class Kingscraft;

    class Renderer {
    public:
        static constexpr int WIDTH = DEFAULT_WINDOW_WIDTH;
        static constexpr int HEIGHT = DEFAULT_WINDOW_HEIGHT;

        Renderer();
        ~Renderer();
        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;


        bool windowShouldClose() const;
        void tick();
        void cleanup();

        enum class RenderState {
            Running,
            Paused,
            Rebuilding
        };

        void pauseRenderer();
        void resumeRenderer();

        void swapchainRecreate(bool recreate) { requestSwapchainRecreate = recreate; }

        // Runs on the renderer thread (dispatched from the registry-reload
        // listener): rebuilds every texture cache and the world renderer from
        // the reloaded registry. The UI binds the same shared texture set, so it
        // follows automatically.
        void rebuildAfterRegistryReload();

        Device& getDevice() { return device; }
        RenderEngine& getRenderEngine() { return *renderEngine; }
        UiWrapper& getUiSystem() { return *uiSystem; }
        ProfilingCapture& getProfileCapture() { return profilingCapture_; }
        PostProcessing& getPostProcessor() { return *postProcessor_; }
        TextureCacheManager& getTextureCacheManager() { return *textureCacheManager_; }
        VkExtent2D getExtent() { return Runtime::get().inputThread->getExtent().toVKExtent(); }
        ChunkUploader& getChunkUploader() { return chunkUploader; }
        double getCpuFrameTimeMs() const { return cpuFrameTimeMs_; }
        double getCpuSubmitMs() const { return cpuSubmitMs_; }

    private:
        void drawFrame(const FrameScene& scene);
        void recreateSwapChain();
        Device device;
        std::unique_ptr<RenderEngine> renderEngine = std::make_unique<RenderEngine>(
            device, Runtime::get().inputThread->getExtent().toVKExtent());
        std::unique_ptr<DescriptorManager> descriptorManager_ = std::make_unique<DescriptorManager>(device);
        std::unique_ptr<TextureCacheManager> textureCacheManager_ = std::make_unique<TextureCacheManager>(device);
        std::unique_ptr<PostProcessing> postProcessor_;
        std::unique_ptr<UiWrapper> uiSystem = std::make_unique<UiWrapper>();
        ProfilingCapture profilingCapture_;
        ChunkUploader chunkUploader;
        WorldRenderer worldRenderer;

        QueueFamilyIndices indices = device.findPhysicalQueueFamilies();
        bool requestSwapchainRecreate = false;
        double cpuFrameTimeMs_ = 0.0;
        double cpuSubmitMs_ = 0.0;
        double lastFrameEnd_ = 0.0;
        double sleepIdleMs_ = 0.0;
        RenderThreadMetrics gpuMetrics_;
        VkExtent2D lastExtent{0, 0};
        RenderState renderState = RenderState::Running;

        bool worldRendererInitialized = false;
    };
} // namespace kc::engine
