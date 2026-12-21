#pragma once

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>

#include <KCLink/Connection.hpp>
#include <KCLink/EventLoop.hpp>
#include <KCLink/RequestHandle.hpp>

#include "engine/Bus/Mailbox.hpp"
#include "engine/IO/Cache/CacheManger.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Observability/Observability.hpp"
#include "engine/Core/Observability/MetricsExchange.hpp"
#include "engine/Renderer/Frame/FrameExchange.hpp"
#include "engine/Core/Threading/Threads/RenderThread.hpp"
#include "engine/Core/Threading/Threads/Kingscraft.hpp"

namespace kc::engine {

    class Engine {
    public:
        Engine() = default;

        // The connection is owned by EngineLauncher; Engine keeps a non-owning
        // reference to it and sends the KCLink handshake during Init.
        void Init(link::Connection& connection);
        void Shutdown();
        static Engine& Get() {
            static Engine instance;
            return instance;
        }

        void run();

        // Called by RenderThread
        void signalStop() {
            running_ = false;
            runCV_.notify_all();
            loop_.quit();
        }

        FrameExchange& getFrameExchange() { return exchange; }
        MetricsExchange& getMetricsExchange() { return metricsExchange; }
        Observability& getDiagnostics() { return diagnostics; }
        CacheManager& getCacheManager() { return cacheManager; }

        // Thread-safe KCLink access. Throws if called before Init() attached
        // the connection.
        link::Connection& getConnection() {
            if (!connection_)
                throw std::logic_error("Engine KCLink connection is not initialized");
            return *connection_;
        }

        // Weak lifetime token for crash-proof request callbacks:
        // Engine::Get().getConnection().sendRequestWithLifetime(request,
        //     Engine::Get().ipcLifetime(), callback);
        std::weak_ptr<void> ipcLifetime() const noexcept { return ipcLifetime_; }

        void gameLogicStopped() {
            if (Runtime::get().renderThread)
                Runtime::get().renderThread->requestTeardown();
        }

        std::shared_ptr<Mailbox> mailbox_;

    private:
        void handleMessage(const link::Message& message);
        void handleDisconnect(link::DisconnectReason reason);

        std::atomic<bool> running_{true};
        std::atomic<bool> runningMailbox{true};

        std::thread mailboxThread;
        std::condition_variable runCV_;
        std::mutex runMtx_;

        link::Connection* connection_ = nullptr;
        link::EventLoop loop_;
        link::RequestHandle pingRequest;
        std::shared_ptr<void> ipcLifetime_ = std::make_shared<int>(0);

        FrameExchange exchange;
        MetricsExchange metricsExchange;
        Observability diagnostics;
        CacheManager cacheManager;
    };

} // namespace kc::engine
