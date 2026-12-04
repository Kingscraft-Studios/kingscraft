#include "common/Platform/Time.hpp"

#include <time.h>

#include <cerrno>
#include <chrono>
#include <system_error>

namespace kc::common::platform {

    void localTime(const std::time_t& time, std::tm& out) {
        ::localtime_r(&time, &out);
    }

    void utcTime(const std::time_t& time, std::tm& out) {
        ::gmtime_r(&time, &out);
    }

    std::int64_t monotonicNanoseconds() {
        timespec value{};
        if (::clock_gettime(CLOCK_MONOTONIC, &value) != 0) {
            throw std::system_error(errno, std::generic_category(), "clock_gettime");
        }
        return static_cast<std::int64_t>(value.tv_sec) * 1000000000LL +
               static_cast<std::int64_t>(value.tv_nsec);
    }

    std::chrono::steady_clock::time_point monotonicTimePoint(std::int64_t nanoseconds) {
        const auto now = monotonicNanoseconds();
        const auto elapsed = std::chrono::nanoseconds(now - nanoseconds);
        return std::chrono::steady_clock::now() -
               std::chrono::duration_cast<std::chrono::steady_clock::duration>(elapsed);
    }

} // namespace kc::common::platform
