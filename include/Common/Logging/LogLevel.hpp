#pragma once

#include <cstdint>

namespace kc::common {

    // Shared across the engine, watchdog and IPC messages. The numeric values
    // are part of the wire format for LogMessage, so do not reorder them.
    enum LogLevel : std::uint8_t {
        DEBUG = 0,
        INFO = 1,
        WARN = 2,
        ERROR = 3
    };

    constexpr const char* logLevelName(LogLevel level) noexcept {
        switch (level) {
        case DEBUG: return "DEBUG";
        case INFO:  return "INFO";
        case WARN:  return "WARN";
        case ERROR: return "ERROR";
        }
        return "UNKNOWN";
    }

} // namespace kc::common
