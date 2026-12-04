#pragma once

#include <chrono>
#include <cstdint>
#include <ctime>

namespace kc::common::platform {

    // Thread-safe local-time conversion. POSIX uses localtime_r, Windows uses
    // localtime_s.
    void localTime(const std::time_t& time, std::tm& out);

    // Thread-safe UTC conversion. POSIX uses gmtime_r, Windows uses gmtime_s.
    void utcTime(const std::time_t& time, std::tm& out);

    // OS-wide monotonic nanoseconds. Values are comparable across processes on
    // the same machine, so one process can hand its start time to another.
    std::int64_t monotonicNanoseconds();

    // Reconstructs a steady_clock time point from a monotonic nanosecond value
    // produced by this function in any process on the same machine.
    std::chrono::steady_clock::time_point monotonicTimePoint(std::int64_t nanoseconds);

} // namespace kc::common::platform
