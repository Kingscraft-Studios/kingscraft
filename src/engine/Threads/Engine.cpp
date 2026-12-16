#include "engine/Threads/Engine.hpp"
#include "engine/Bus/MessageBus.hpp"
#include "../Core/Bootstrapper.hpp"
#include "engine/Event/detail/CurrentThread.hpp"

#include <chrono>
#include <exception>
#include <stdexcept>
#include <string>

#include "engine/Core/Registry/Registries.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Threading/WorkerPool.hpp"
#include "common/IPC/KCLinkMessage.hpp"
#include "common/IPC/Messages/ControlMessages.hpp"
#include "engine/Threads/InputThread.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

#include <utility>

namespace kc::engine {

    void Engine::Init(link::Connection& connection) {
        connection_ = &connection;

        loop_.watch(*connection_,
            [this](link::Connection&, const link::Message& message) {
                handleMessage(message);
            },
            [this](link::Connection&, link::DisconnectReason reason) {
                handleDisconnect(reason);
            });

        // Handshake before the heavy setup starts; the Watchdog is already
        // dispatching requests and the Connection buffers any early reply.
        pingRequest = connection_->sendRequest(common::ipc::PingMessage{}.toLinkMessage(), [](const link::Message& response) {
                const auto decoded = common::ipc::KCLinkMessage::fromLinkMessage(response);
                if (decoded && decoded->typeName() == common::ipc::PongMessage::kTypeName) {
                    LogUtils::info(ThreadName::Engine, "Core", "Connection to Watchdog Established Successfully!");
                    return;
                }

                LogUtils::warn(ThreadName::Engine, "Core",
                               "Unexpected response to Watchdog ping.");
            });

        // Engine Specific Init
        mailbox_ = std::make_shared<Mailbox>();
        MessageBus::Get().subscribe(ThreadName::Engine, mailbox_);
        mailboxThread = std::thread([this]() {
            detail::setCurrentThread(ThreadName::Engine);
            while (runningMailbox) {
                Message msg;
                while (mailbox_->pop_for(msg, std::chrono::milliseconds(100))) {
                    if (msg.payload) {
                        msg.payload();
                    }
                }
            }
        });

        Bootstrapper::Init();
        Bootstrapper::Get().load();

        // Init Runtime Members
        Runtime::get().inputThread = WorkerPool::get().startPersistentWorker<InputThread>(Workers::Input);

        // Workers
        WorkerPool::get().startWorker([]{ Registries::build(); });

        Runtime::get().renderThread = WorkerPool::get().startPersistentWorker<RenderThread>(Workers::Renderer);
        Runtime::get().renderThread->setQuitCallback([this]() { signalStop(); });

        // Start GameLogic
        Runtime::get().kingscraft = WorkerPool::get().startPersistentWorker<Kingscraft>(Workers::Kingscraft);

        diagnostics.start();

        LogUtils::info(ThreadName::Engine, "Core", "Engine initialized");
    }

    void Engine::run() {
        detail::setCurrentThread(ThreadName::Engine);

        if (!running_.load()) return;

        if (connection_) {
            try {
                loop_.run();
            } catch (const std::exception& error) {
                LogUtils::error(ThreadName::Engine, "Core", StringUtils::build("KCLink failure: {}", error.what()));
                handleDisconnect(link::DisconnectReason::PeerLost);
            }
            return;
        }

        // Fallback for runs without a KCLink connection: wait for shutdown.
        std::unique_lock lock(runMtx_);
        runCV_.wait(lock, [this]() { return !running_.load(); });
    }

    void Engine::Shutdown() {
        LogUtils::info(ThreadName::Engine, "Core", "Engine shutting down");

        WorkerPool::get().stopPersistentWorker(Workers::Kingscraft);
        WorkerPool::get().stopPersistentWorker(Workers::Renderer);
        WorkerPool::get().stopPersistentWorker(Workers::Input);

        diagnostics.cleanup();

        Bootstrapper::Shutdown();

        // Engine Specific Shutdown
        runningMailbox = false;
        if (mailboxThread.joinable()) mailboxThread.join();
    }

    void Engine::handleMessage(const link::Message& message) {
        const common::ipc::KCLinkMessage::Ptr decoded =
            common::ipc::KCLinkMessage::fromLinkMessage(message);
        if (!decoded) {
            LogUtils::warn(ThreadName::Engine, "Core",
                           "Dropped unknown or malformed KCLink message.");
            return;
        }

        LogUtils::warn(ThreadName::Engine, "Core",
                       StringUtils::build("Unexpected KCLink message: {}",
                           decoded->typeName()));
    }

    void Engine::handleDisconnect(link::DisconnectReason reason) {
        if (reason == link::DisconnectReason::Graceful) {
            LogUtils::info(ThreadName::Engine, "Core", "Watchdog closed the KCLink connection.");
        } else {
            LogUtils::error(ThreadName::Engine, "Core", "Lost KCLink connection to Watchdog.");
        }

        MessageBus::Get().send(ThreadName::Input, []() {
        if (auto* input = Runtime::get().inputThread)
            input->setWindowClose();
        });
    }

} // namespace kc::engine
