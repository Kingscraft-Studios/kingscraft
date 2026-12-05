#include "common/Logging/LogHeader.hpp"

#include "common/Platform/SystemInfo.hpp"
#include "common/Platform/Time.hpp"
#include "common/StringUtils.hpp"

#include <cstddef>
#include <ctime>
#include <string>

namespace kc::common {
    namespace {
        constexpr std::size_t bannerWidth = 64;
        constexpr int labelWidth = 13;

        std::string buildConfiguration() {
#if defined(NDEBUG)
            return "Release";
#else
            return "Debug";
#endif
        }

        std::string compilerName() {
#if defined(__clang__)
            return StringUtils::build("Clang {}", __clang_version__);
#elif defined(__GNUC__)
            return StringUtils::build("GCC {}", __VERSION__);
#elif defined(_MSC_VER)
            return StringUtils::build("MSVC {}.{}", _MSC_VER / 100, _MSC_VER % 100);
#else
            return "Unknown compiler";
#endif
        }

        std::string architectureName(const platform::SystemInfo& system) {
            if (!system.architecture.empty() && system.architecture != "unknown") {
                return system.architecture;
            }

#if defined(__x86_64__) || defined(_M_X64)
            return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
            return "arm64";
#elif defined(__i386__) || defined(_M_IX86)
            return "x86";
#else
            return "unknown";
#endif
        }

        // Derives the current UTC offset from the local and UTC breakdowns of
        // the same instant, so it does not depend on strftime's %z support.
        std::string utcOffset(std::time_t now) {
            std::tm utc{};
            platform::utcTime(now, utc);
            utc.tm_isdst = -1;

            const std::time_t utcAsLocal = std::mktime(&utc);
            if (utcAsLocal == static_cast<std::time_t>(-1)) return {};

            const long offset = static_cast<long>(std::difftime(now, utcAsLocal));
            if (offset == 0) return "UTC";

            const long absolute = offset < 0 ? -offset : offset;

            return StringUtils::build("UTC{}{:02}:{:02}", offset < 0 ? '-' : '+',
                                       absolute / 3600, (absolute % 3600) / 60);
        }

        std::string sessionTime() {
            const std::time_t now = std::time(nullptr);
            const std::string date =
                platform::formatLocalTime(now, platform::DATE_TIME_FORMAT);

            const std::string offset = utcOffset(now);
            return offset.empty() ? date : StringUtils::build("{} {}", date, offset);
        }

        std::string field(const char* label, std::string_view value) {
            return StringUtils::build("  {:<{}}{}", label, labelWidth, value);
        }
    }

    std::string formatStartupHeader(const StartupHeaderInfo& info) {
        const platform::SystemInfo system = platform::systemInfo();
        const std::string architecture = architectureName(system);
        const std::string separator(bannerWidth, '=');

        return StringUtils::build(
            "{}\n  {}\n{}\n{}\n{}\n{}\n{}\n{}\n{}\n{}\n{}",
            separator,
            info.applicationName,
            std::string(bannerWidth, '-'),
            field("Version", info.version),
            field("Build", StringUtils::build("{} ({}, {})", buildConfiguration(),
                                               compilerName(), architecture)),
            field("Platform", StringUtils::build("{} {}", system.osName, system.osVersion)),
            field("Session", sessionTime()),
            field("Process", info.process),
            field("IPC", info.ipcEndpoint),
            field("Log File", info.logFile),
            separator);
    }

} // namespace kc::common
