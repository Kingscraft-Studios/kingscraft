#pragma once

#include "common/Logging/LogLevel.hpp"
#include "common/Platform/Time.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>

namespace kc::watchdog {

    // Writes Watchdog and forwarded Game Engine lines to logs/latest.log and
    // mirrors them to the terminal. Thread-safe. If the file cannot be opened,
    // terminal logging still works.
    class WatchdogLog {
    public:
        static void initialize();
        static void shutdown();

        // Writes the startup banner as the first content of latest.log. Banner
        // lines are written without the [uptime/LEVEL] prefix so the box stays
        // aligned.
        static void writeStartupHeader(std::string_view applicationName,
                                       std::string_view version);

        static void info(std::string_view message);
        static void warn(std::string_view message);
        static void error(std::string_view message);

        // Engine lines are already fully formatted by LogUtils.
        static void writeEngineLine(common::LogLevel level, std::string_view formattedMessage);

        // The Watchdog-owned monotonic start time, handed to the Engine at
        // spawn so both processes share one timeline.
        static std::int64_t startTime() noexcept {
            return startNanos_;
        }

    private:
        static std::string formatLine(common::LogLevel level, std::string_view message);
        static void writeLine(common::LogLevel level, std::string_view line);
        static void writeBanner(std::string_view banner);
        static void rotateLatest();

        static std::filesystem::path directory();
        static std::filesystem::path latestFile();

        inline static std::ofstream file_;
        inline static std::mutex mutex_;
        inline static std::int64_t startNanos_ = 0;
    };

} // namespace kc::watchdog
