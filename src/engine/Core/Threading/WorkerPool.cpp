#include "engine/Core/Threading/WorkerPool.hpp"

#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Threading/Threads/InputThread.hpp"
#include "engine/Core/Threading/Threads/Kingscraft.hpp"
#include "engine/Core/Threading/Threads/RenderThread.hpp"
#include "engine/Event/Meta/CurrentThread.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

namespace kc::engine {
    void WorkerPool::bindWorker(Workers worker, GenericThread* instance) noexcept {
        Runtime& runtime = Runtime::get();
        switch (worker) {
            case Workers::Renderer:   runtime.renderThread = static_cast<RenderThread*>(instance); break;
            case Workers::Kingscraft: runtime.kingscraft   = static_cast<Kingscraft*>(instance); break;
            case Workers::Input:      runtime.inputThread  = static_cast<InputThread*>(instance); break;
        }
    }

    void WorkerPool::start() {
        LogUtils::info(ThreadName::Engine, "Worker Pool", "Worker pool starting");
        running = true;
        mailboxThread = std::thread([this](){ run();});
    }

    void WorkerPool::run() {
        auto registration = setCurrentThread(ThreadName::Worker);
        while (running) {
            reapFinishedWorkers();  // ← continuous cleanup, no dependency on startWorker()
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    void WorkerPool::stop() {
        running = false;

        // Phase 1 - quiesce: signal every persistent worker while all objects
        // and Runtime pointers are still alive, then join every thread.
        for (auto& [worker, entry] : persistentThread) {
            GenericThread* instance = entry.instance.get();
            MessageBus::Get().send(workerToThreadName(worker), [instance]() {
                instance->signalQuit();
            });
        }
        for (auto& [worker, entry] : persistentThread) {
            if (entry.nativeThread.joinable()) {
                entry.nativeThread.join();
            }
            MessageBus::Get().unsubscribe(workerToThreadName(worker));
        }

        {
            std::lock_guard lock(transientMutex);
            for (auto& w : transientWorkers) {
                w.done.wait();
                w.thread.join();
            }
            transientWorkers.clear();
        }

        if (mailboxThread.joinable())
            mailboxThread.join();

        // Phase 2 - teardown: no threads can read Runtime anymore. Only now is
        // it safe to destroy the instances and clear the pointers.
        Runtime::get().finishTeardown();
        persistentThread.clear();
        Runtime::get().unbindAllWorkers();

        LogUtils::info(ThreadName::Engine, "Worker Pool", "Worker pool stopped");
    }

    void WorkerPool::stopPersistentWorker(Workers worker) {
        auto it = persistentThread.find(worker);
        if (it == persistentThread.end()) {
            LogUtils::warn(ThreadName::Engine, "Worker Pool", "Thread isn't present");
            return;
        }

        GenericThread* instance = it->second.instance.get();
        MessageBus::Get().send(workerToThreadName(worker), [instance]() {
            // Call interface stop method
            instance->signalQuit();
        });

        // Join native thread
        if (it->second.nativeThread.joinable()) {
            it->second.nativeThread.join();
        }

        MessageBus::Get().unsubscribe(workerToThreadName(worker));
        // Instance and Runtime pointer remain valid until stop()'s teardown phase.
    }

    std::shared_future<void> WorkerPool::startWorker(std::function<void()> task) {
        std::promise<void> p;
        std::shared_future<void> shared = p.get_future().share();

        std::lock_guard lock(transientMutex);

        transientWorkers.emplace_back(TransientWorker{
            std::thread([task = std::move(task), p = std::move(p)]() mutable {
                auto registration = setCurrentThread(ThreadName::Worker);
                try {
                    task();
                } catch (const std::exception& e) {
                    LogUtils::error(ThreadName::Engine, "Worker Pool", StringUtils::build("Worker task threw: {}", e.what()));
                } catch (...) {
                    LogUtils::error(ThreadName::Engine, "Worker Pool", "Worker task threw an unknown exception");
                }
                p.set_value();
            }),
            shared
        });

        return shared;
    }

    void WorkerPool::reapFinishedWorkers() {          // caller holds transientMutex_
        for (auto it = transientWorkers.begin(); it != transientWorkers.end();) {
            if (it->done.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
                it->thread.join();      // finished → instant
                it = transientWorkers.erase(it);
            } else ++it;
        }
    }

    WorkerPool::PersistentWorkerEntry* WorkerPool::findWorker(Workers worker) {
        auto it = persistentThread.find(worker);
        if (it != persistentThread.end()) {
            return &it->second;
        }
        return nullptr;
    }
}
