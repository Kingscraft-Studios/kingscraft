#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>

#include "engine/Threads/BaseThread.hpp"
#include "engine/Bus/Mailbox.hpp"
#include "engine/Renderer/Renderer.hpp"

namespace kc::engine {

    class RenderThread : public BaseThread{
    public:
        void start() override;
        void run() override;
        void stop() override;
        void signalQuit() override;

        void setQuitCallback(std::function<void()> cb) { quitCallback_ = std::move(cb); }
        void recreateSwapchain(bool recreate) {
            app->swapchainRecreate(recreate);
        }

        void reloadRegistryResources() {
            app->rebuildAfterRegistryReload();
        }

        void requestTeardown();

        UiWrapper& getUI() { return app->getUiSystem(); }
        ProfilingCapture& getProfilerCapture() { return app->getProfileCapture(); }
        Renderer& getRenderer() { return *app; }
        TextureCacheManager& getTextureCacheManager() { return app->getTextureCacheManager();}
        Device& getDevice() { return app->getDevice(); }
        ChunkUploader& getChunkUploader() { return  app->getChunkUploader(); }
    private:
        std::function<void()> quitCallback_;
        std::shared_ptr<Mailbox> mailbox_;
        std::unique_ptr<Renderer> app = std::make_unique<Renderer>();

        std::atomic<bool> teardownRequested = false;
        std::mutex teardownMtx;
        std::condition_variable teardownCv;
    };

} // namespace kc::engine
