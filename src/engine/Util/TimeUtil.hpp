#pragma once
#include <chrono>
#include <cstdint>
#include <ctime>
#include <string>

#include "common/Platform/Time.hpp"

namespace kc::engine {

class TimeUtil {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
private:
    inline static TimePoint startTime{};
    inline static bool initialized = false;

public:
    static void Init() {
        Init(Clock::now());
    }

    // Used when another process owns the timer: the origin is the absolute
    // steady-clock time the owner started at, so both processes report uptime
    // against the same instant.
    static void Init(TimePoint origin) {
        startTime = origin;
        initialized = true;
    }

    // Reconstructs the owner's origin from platform monotonic nanoseconds.
    // Values come from common::platform::monotonicNanoseconds() and are comparable
    // across processes on the same machine.
    static void InitFromNanos(std::int64_t nanoseconds) {
        Init(common::platform::monotonicTimePoint(nanoseconds));
    }

    // raw current time
    static TimePoint now() {
        return Clock::now();
    }

    // uptime in seconds (float/double style for engine use)
    static double uptimeSeconds() {
        using namespace std::chrono;
        return duration<double>(now() - startTime).count();
    }

    // uptime in milliseconds
    static long long uptimeMs() {
        using namespace std::chrono;
        return duration_cast<milliseconds>(now() - startTime).count();
    }

    // uptime in seconds (fixed type if you prefer consistency)
    static float uptime() {
        using namespace std::chrono;
        return duration<float>(now() - startTime).count();
    }

    // Date-only timestamp used for archived files (e.g. "2026-12-05").
    static std::string getCurrentFileTimestamp() {
        return formatFileTimestamp(std::chrono::system_clock::now());
    }

    static std::string formatFileTimestamp(std::chrono::system_clock::time_point timePoint) {
        const std::time_t time = std::chrono::system_clock::to_time_t(timePoint);
        return common::platform::formatLocalTime(
            time, common::platform::FILE_TIMESTAMP_FORMAT);
    }

    static bool isInitialized() {
        return initialized;
    }
};

}
