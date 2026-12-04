#include "common/Logging/LogHeader.hpp"

#include "common/Platform/SystemInfo.hpp"
#include "common/Platform/Time.hpp"

#include <cstddef>
#include <ctime>
#include <iomanip>
#include <sstream>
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
            return std::string("Clang ") + __clang_version__;
#elif defined(__GNUC__)
            return std::string("GCC ") + __VERSION__;
#elif defined(_MSC_VER)
            std::ostringstream version;
            version << "MSVC " << (_MSC_VER / 100) << '.' << (_MSC_VER % 100);
            return version.str();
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

            std::ostringstream value;
            value << "UTC" << (offset < 0 ? '-' : '+')
                  << std::setfill('0') << std::setw(2) << absolute / 3600
                  << ':' << std::setw(2) << (absolute % 3600) / 60;
            return value.str();
        }

        std::string sessionTime() {
            const std::time_t now = std::time(nullptr);

            std::tm local{};
            platform::localTime(now, local);

            char date[32]{};
            std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", &local);

            const std::string offset = utcOffset(now);
            return offset.empty() ? std::string(date)
                                  : std::string(date) + " " + offset;
        }

        std::string field(const char* label, std::string_view value) {
            std::ostringstream line;
            line << "  " << std::left << std::setw(labelWidth) << label << value;
            return line.str();
        }
    }

    std::string formatStartupHeader(const StartupHeaderInfo& info) {
        const platform::SystemInfo system = platform::systemInfo();
        const std::string architecture = architectureName(system);

        std::ostringstream banner;
        banner << std::string(bannerWidth, '=') << '\n';
        banner << "  " << info.applicationName << '\n';
        banner << std::string(bannerWidth, '-') << '\n';
        banner << field("Version", info.version) << '\n';
        banner << field("Build", buildConfiguration() + " (" + compilerName() +
                                     ", " + architecture + ")") << '\n';
        banner << field("Platform", system.osName + " " + system.osVersion) << '\n';
        banner << field("Session", sessionTime()) << '\n';
        banner << field("Process", info.process) << '\n';
        banner << field("IPC", info.ipcEndpoint) << '\n';
        banner << field("Log File", info.logFile) << '\n';
        banner << std::string(bannerWidth, '=');
        return banner.str();
    }

} // namespace kc::common
