#pragma once
#include "engine/Bus/Message.hpp"
#include "engine/Core/Threading/Runtime.hpp"

namespace kc::engine {

    inline thread_local ThreadName t_currentThread = ThreadName::Unknown;

    inline ThreadName currentThread() {
        return t_currentThread;
    }

    // Call once at a thread's entry point and keep the returned guard alive for
    // the thread's lifetime. Sets the thread-local name and registers the thread
    // with Runtime's startup/teardown synchronization in one step.
    [[nodiscard]] inline Runtime::ScopedThreadRegistration setCurrentThread(ThreadName name) noexcept {
        t_currentThread = name;
        return Runtime::ScopedThreadRegistration(name);
    }

}
