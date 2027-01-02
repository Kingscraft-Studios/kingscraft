#include "engine/Core/Threading/Threads/RenderThread.hpp"
#include "engine/Bus/MessageBus.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {
    void RenderThread::start() {
        mailbox_ = MakeSharedPtr<Mailbox>();
        MessageBus::Get().subscribe(ThreadName::Renderer, mailbox_);
    }

    void RenderThread::run() {
        while (!app->windowShouldClose()) {
            Message msg;
            while (mailbox_->try_pop(msg)) {
                if (msg.payload) msg.payload();
            }
            app->tick();
        }

        stop();
    }

    void RenderThread::stop() {
        MessageBus::Get().unsubscribe(ThreadName::Renderer);
        app->cleanup();
        // Only a real window close drives Engine::signalQuit(); a forced quit
        // during Engine::Shutdown() must not re-enter the engine's shutdown.
        if (!quitRequested_.load(std::memory_order_acquire) && quitCallback_)
            quitCallback_();
        app.reset();
    }

    void RenderThread::signalQuit() {
        quitRequested_.store(true, std::memory_order_release);
        if (mailbox_) mailbox_->stop();
    }
} // namespace kc::engine
