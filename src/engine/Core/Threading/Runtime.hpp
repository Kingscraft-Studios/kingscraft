#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <mutex>

#include "engine/Bus/Message.hpp"

namespace kc::engine {
    class RenderThread;
    class Kingscraft;
    class InputThread;

    class Runtime {
    public:
        static Runtime& get();

        // Non-owning pointers pointing to the instances managed by WorkerPool.
        // Invariant: non-null and pointing to live objects for the entire window
        // between the startup barrier and the teardown barrier. WorkerPool::stop()
        // joins every thread before clearing these pointers.
        RenderThread* renderThread = nullptr;
        Kingscraft*   kingscraft = nullptr;
        InputThread*  inputThread = nullptr;

        // RAII registration for any thread. Construction marks the thread alive
        // (MessageBus gates delivery on this), destruction marks it dead. New
        // threads get automatic synchronization just by creating one of these
        // at their entry point.
        class ScopedThreadRegistration {
        public:
            explicit ScopedThreadRegistration(ThreadName name) noexcept;
            ~ScopedThreadRegistration() noexcept;
            ScopedThreadRegistration(const ScopedThreadRegistration&) = delete;
            ScopedThreadRegistration& operator=(const ScopedThreadRegistration&) = delete;

        private:
            ThreadName name_;
        };

        bool isThreadAlive(ThreadName name) const noexcept;
        std::size_t aliveThreadCount() const noexcept;

        // Startup barrier: any thread launched while the gate is closed waits
        // here after publishing its state, so no start()/run() executes before
        // all subsystem pointers are available.
        void beginStartup();
        void finishStartup();
        void waitForStartup();

        // Teardown barrier: called after all threads have joined, before
        // WorkerPool destroys the instances and clears the pointers.
        void finishTeardown();
        void unbindAllWorkers() noexcept;

    private:
        Runtime();
        ~Runtime() = default;

        friend class ScopedThreadRegistration;
        void registerThread(ThreadName name) noexcept;
        void unregisterThread(ThreadName name) noexcept;

        // Count rather than bool so multiple transient workers can share a name.
        std::array<std::atomic<int>, kThreadNameCount> alive_{};

        std::mutex startupMtx_;
        std::condition_variable startupCv_;
        bool startupGateOpen_ = true; // guarded by startupMtx_
    };
}
