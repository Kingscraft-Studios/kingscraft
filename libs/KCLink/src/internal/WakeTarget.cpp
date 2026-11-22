#include "internal/WakeTarget.hpp"

#include <unistd.h>

#include <cstdint>

namespace kc::link::detail {

    WakeTarget::WakeTarget(int descriptor) noexcept : descriptor(descriptor) {}

    void WakeTarget::wake() noexcept {
        if (descriptor < 0) return;
        const std::uint64_t value = 1;
        const ssize_t written = ::write(descriptor, &value, sizeof(value));
        (void)written;
    }

}
