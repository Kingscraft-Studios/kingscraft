#include "engine/Core/Threading/Runtime.hpp"

#include <cassert>

#include "engine/Event/Meta/CurrentThread.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

namespace kc::engine {
    Runtime::Runtime() {
        for (auto& count : alive_) {
            count.store(0, std::memory_order_relaxed);
        }
    }

    Runtime& Runtime::get() {
        static Runtime instance;
        return instance;
    }

    Runtime::ScopedThreadRegistration::ScopedThreadRegistration(ThreadName name) noexcept
        : name_(name) {
        Runtime::get().registerThread(name);
    }

    Runtime::ScopedThreadRegistration::~ScopedThreadRegistration() noexcept {
        Runtime::get().unregisterThread(name_);
        t_currentThread = ThreadName::Unknown;
    }

    void Runtime::registerThread(ThreadName name) noexcept {
        if (!isValidThreadName(name)) return;
        alive_[threadNameIndex(name)].fetch_add(1, std::memory_order_acq_rel);
    }

    void Runtime::unregisterThread(ThreadName name) noexcept {
        if (!isValidThreadName(name)) return;
        const int previous = alive_[threadNameIndex(name)].fetch_sub(1, std::memory_order_acq_rel);
        assert(previous > 0 && "Unregistering a thread that was not registered");
        (void)previous;
    }

    bool Runtime::isThreadAlive(ThreadName name) const noexcept {
        if (!isValidThreadName(name)) return false;
        return alive_[threadNameIndex(name)].load(std::memory_order_acquire) > 0;
    }

    std::size_t Runtime::aliveThreadCount() const noexcept {
        std::size_t total = 0;
        for (const auto& count : alive_) {
            const int value = count.load(std::memory_order_acquire);
            if (value > 0) total += static_cast<std::size_t>(value);
        }
        return total;
    }

    void Runtime::beginStartup() {
        std::lock_guard lock(startupMtx_);
        startupGateOpen_ = false;
    }

    void Runtime::finishStartup() {
        {
            std::lock_guard lock(startupMtx_);
            startupGateOpen_ = true;
        }
        startupCv_.notify_all();
    }

    void Runtime::waitForStartup() {
        std::unique_lock lock(startupMtx_);
        startupCv_.wait(lock, [this]() { return startupGateOpen_; });
    }

    void Runtime::finishTeardown() {
        // The Engine main thread stays alive until EngineLauncher returns; every
        // other registered thread must have exited before instances are destroyed.
        for (std::size_t i = 0; i < kThreadNameCount; ++i) {
            const ThreadName name = static_cast<ThreadName>(i);
            if (name == ThreadName::Unknown || name == ThreadName::Engine) continue;
            const int count = alive_[i].load(std::memory_order_acquire);
            if (count != 0) {
                LogUtils::error(ThreadName::Engine, "Runtime", StringUtils::build(
                    "Teardown barrier violated: {} thread(s) still registered for ThreadName {}",
                    count, static_cast<int>(name)));
                assert(false && "Runtime torn down while worker threads are still alive");
            }
        }
    }

    void Runtime::unbindAllWorkers() noexcept {
        renderThread = nullptr;
        kingscraft = nullptr;
        inputThread = nullptr;
    }
}
