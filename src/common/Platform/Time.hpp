#pragma once

#include <chrono>
#include <cstdint>
#include <ctime>
#include <string>

namespace kc::common::platform {

    // Thread-safe local-time conversion. POSIX uses localtime_r, Windows uses
    // localtime_s.
    void localTime(const std::time_t& time, std::tm& out);

    // strftime patterns shared by logging, the watchdog and the profiler so the
    // on-disk and console timestamp formats cannot drift apart. Archived files
    // use the date only; rotation adds a _N suffix when a same-day archive
    // already exists.
    inline constexpr const char* DATE_TIME_FORMAT = "%Y-%m-%d %H:%M:%S";
    inline constexpr const char* FILE_TIMESTAMP_FORMAT = "%Y-%m-%d";

    // Formats a local time with a strftime pattern.
    inline std::string formatLocalTime(const std::time_t& time, const char* format) {
        std::tm local{};
        localTime(time, local);

        char buffer[64]{};
        std::strftime(buffer, sizeof(buffer), format, &local);
        return buffer;
    }

    // Thread-safe UTC conversion. POSIX uses gmtime_r, Windows uses gmtime_s.
    void utcTime(const std::time_t& time, std::tm& out);

    // OS-wide monotonic nanoseconds. Values are comparable across processes on
    // the same machine, so one process can hand its start time to another.
    std::int64_t monotonicNanoseconds();

    // Reconstructs a steady_clock time point from a monotonic nanosecond value
    // produced by this function in any process on the same machine.
    std::chrono::steady_clock::time_point monotonicTimePoint(std::int64_t nanoseconds);

} // namespace kc::common::platform
