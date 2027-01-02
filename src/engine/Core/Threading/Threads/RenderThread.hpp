#pragma once
#include <atomic>
#include <functional>
#include <memory>

#include "engine/Core/Threading/Threads/GenericThread.hpp"
#include "engine/Bus/Mailbox.hpp"
#include "engine/Renderer/Renderer.hpp"
#include "engine/Util/Ptr.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

    class RenderThread : public GenericThread{
    public:
        void start() override;
        void run() override;
        void stop() override;
        void signalQuit() override;

        void setQuitCallback(std::function<void()> cb) { quitCallback_ = std::move(cb); }
        void recreateSwapchain(bool recreate) {
            app->swapchainRecreate(recreate);
        }

        UiWrapper& getUI() { return app->getUiSystem(); }
        Renderer& getRenderer() { return *app; }
        TextureCacheManager& getTextureCacheManager() { return app->getTextureCacheManager();}
        Device& getDevice() { return app->getDevice(); }
        ChunkUploader& getChunkUploader() { return  app->getChunkUploader(); }
    private:
        std::function<void()> quitCallback_;
        SharedPtr<Mailbox> mailbox_;
        Ptr<Renderer> app = MakePtr<Renderer>();
        std::atomic<bool> quitRequested_{false};
    };

} // namespace kc::engine
