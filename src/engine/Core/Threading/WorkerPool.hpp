#pragma once
#include <future>
#include <thread>
#include <unordered_map>

#include "engine/Bus/Mailbox.hpp"
#include "engine/Bus/MessageBus.hpp"
#include "engine/Event/Meta/CurrentThread.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Threading/Threads/GenericThread.hpp"
#include "engine/Util/LogUtils.hpp"

namespace kc::engine {

    enum class Workers {
        Kingscraft,
        Renderer,
        Input
    };

    class WorkerPool {
    public:

        static WorkerPool& get() { static WorkerPool pool; return pool; }

        // Lifecycle
        void start();
        void stop();
        void run();

        // Persistent Thread API
        template <typename T, typename... Args>
        T* startPersistentWorker(Workers worker, Args&&... args) {
            static_assert(std::is_base_of_v<GenericThread, T>, "T must derive from BaseThread");

            if (findWorker(worker) != nullptr) {
                LogUtils::error(ThreadName::Engine, "Worker Pool", "Thread already exists");
                return nullptr;
            }

            std::promise<std::unique_ptr<GenericThread>> promise;
            std::future<std::unique_ptr<GenericThread>> future = promise.get_future();

            ThreadName threadName = workerToThreadName(worker);

            std::thread t([p = std::move(promise), threadName, worker,
                           ...capturedArgs = std::forward<Args>(args)]() mutable {
                auto registration = setCurrentThread(threadName);
                auto instance = std::make_unique<T>(std::forward<decltype(capturedArgs)>(capturedArgs)...);
                GenericThread* rawPtr = instance.get();
                bindWorker(worker, rawPtr);
                p.set_value(std::move(instance));

                // All subsystem pointers are published before any start()/run().
                Runtime::get().waitForStartup();
                rawPtr->start();
                rawPtr->run();
            });

            auto instance = future.get();

            // Cache a raw pointer to the exact instance before moving it into the map
            T* typedRawPtr = static_cast<T*>(instance.get());

            persistentThread.try_emplace(worker, PersistentWorkerEntry{std::move(instance), std::move(t)});

            return typedRawPtr;
        }
        // Phase 1 of shutdown: signal and join one worker without destroying it.
        void stopPersistentWorker(Workers worker);

        std::shared_future<void> startWorker(std::function<void()> task);

    private:
        static void bindWorker(Workers worker, GenericThread* instance) noexcept;

        struct PersistentWorkerEntry {
            std::unique_ptr<GenericThread> instance;
            std::thread nativeThread;
        };

        struct TransientWorker {
            std::thread thread;
            std::shared_future<void> done;    // completion signal, so stop() never over-joins
        };

        PersistentWorkerEntry* findWorker(Workers worker);
        void reapFinishedWorkers();
        ThreadName workerToThreadName(Workers worker) {
            switch (worker) {
                case Workers::Input: return ThreadName::Input;
                case Workers::Kingscraft: return ThreadName::GameLogic;
                case Workers::Renderer: return ThreadName::Renderer;
            }
            return ThreadName::Engine;
        }

        std::unordered_map<Workers, PersistentWorkerEntry> persistentThread;

        std::vector<TransientWorker> transientWorkers;
        std::mutex transientMutex;

        std::thread mailboxThread;

        std::atomic<bool> running = false;
    };
}
