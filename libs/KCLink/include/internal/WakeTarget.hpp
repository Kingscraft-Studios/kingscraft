#pragma once

#ifndef KCLINK_INTERNAL_COMPILATION
#error "KCLink internal header: not part of the public API"
#endif

#include <memory>

namespace kc::link::detail {

    // A non-owning handle to an EventLoop's eventfd. Connections keep a weak
    // reference so a wake request issued after the loop is destroyed is a
    // safe no-op.
    struct WakeTarget {
        explicit WakeTarget(int descriptor) noexcept;

        void wake() noexcept;

        int descriptor;
    };

    using WakeTargetPtr = std::shared_ptr<WakeTarget>;
    using WeakWakeTarget = std::weak_ptr<WakeTarget>;

}
