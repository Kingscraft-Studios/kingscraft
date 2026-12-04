#include "common/Platform/Time.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <chrono>
#include <system_error>

namespace kc::common::platform {

    void localTime(const std::time_t& time, std::tm& out) {
        ::localtime_s(&out, &time);
    }

    void utcTime(const std::time_t& time, std::tm& out) {
        ::gmtime_s(&out, &time);
    }

    std::int64_t monotonicNanoseconds() {
        LARGE_INTEGER frequency{};
        LARGE_INTEGER counter{};
        if (::QueryPerformanceFrequency(&frequency) == FALSE ||
            ::QueryPerformanceCounter(&counter) == FALSE) {
            throw std::system_error(static_cast<int>(::GetLastError()),
                                    std::system_category(), "QueryPerformanceCounter");
        }

        const long double nanoseconds =
            static_cast<long double>(counter.QuadPart) * 1000000000.0L /
            static_cast<long double>(frequency.QuadPart);
        return static_cast<std::int64_t>(nanoseconds);
    }

    std::chrono::steady_clock::time_point monotonicTimePoint(std::int64_t nanoseconds) {
        const auto now = monotonicNanoseconds();
        const auto elapsed = std::chrono::nanoseconds(now - nanoseconds);
        return std::chrono::steady_clock::now() -
               std::chrono::duration_cast<std::chrono::steady_clock::duration>(elapsed);
    }

} // namespace kc::common::platform
