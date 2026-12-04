#include "engine/Core/Registries.hpp"

#include "engine/Bus/MessageBus.hpp"
#include "engine/Bus/Mailbox.hpp"
#include "engine/Core/RegistryCatalog.hpp"
#include "engine/Core/WorkerPool.hpp"
#include "engine/Event/EventManager.hpp"
#include "engine/Util/LogUtils.hpp"

#include <chrono>
#include <stdexcept>

#include "engine/Util/StringUtils.hpp"

namespace kc::engine {
    std::atomic<bool> Registries::built_{false};
    std::mutex Registries::mutex_;
    std::condition_variable Registries::cv_;
    std::mutex Registries::buildMutex_;

    void Registries::build() {
        auto mailbox = std::make_shared<Mailbox>();
        MessageBus::Get().subscribe(ThreadName::Registry, mailbox);
        int pending = 0;

        addAllRegistry(pending);

        while (pending > 0) {
            Message msg;
            if (mailbox->pop_for(msg, std::chrono::milliseconds(100))) {
                if (msg.payload) msg.payload();
            }
        }

        MessageBus::Get().unsubscribe(ThreadName::Registry);

        {
            std::lock_guard<std::mutex> lock(mutex_);
            built_.store(true);
        }
        cv_.notify_all();
    }

    std::shared_future<void> Registries::reload() {
        return WorkerPool::get().startWorker([]() {
            // Serializes overlapping reloads: build() re-subscribes the
            // ThreadName::Registry mailbox key, so two wholly concurrent
            // reloads must never interleave.
            std::lock_guard<std::mutex> lock(buildMutex_);

            const auto started = std::chrono::steady_clock::now();
            LogUtils::info(ThreadName::Worker, "Registry", "Registry reload starting...");

            try {
                clearAllRegistry();

                build();

                EventManager::get().callEvent<RegistryReloadEvent>();

                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();

                LogUtils::info(ThreadName::Worker, "Registry", StringUtils::build("Registry reload completed in ", elapsed, "ms."));
            } catch (const std::runtime_error& e) {
                LogUtils::error(ThreadName::Worker, "Registry", StringUtils::build("Registry reload failed: ", e.what()));
            } catch (...) {
                LogUtils::error(ThreadName::Worker, "Registry", "Registry reload failed with an unknown exception.");
            }
        });
    }

    void Registries::addAllRegistry(int& pending) {
        RegistryCatalog::buildAll(pending);
    }

    void Registries::clearAllRegistry() {
        RegistryCatalog::clearAll();
    }
} // namespace kc::engine