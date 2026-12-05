#include "watchdog/WatchdogLog.hpp"
#include "common/StringUtils.hpp"

#include "common/FileArchive.hpp"
#include "common/Logging/LogHeader.hpp"
#include "common/Platform/FileMetadata.hpp"
#include "common/Platform/Ipc.hpp"
#include "common/Platform/Process.hpp"

#include <ctime>
#include <iostream>
#include <string>
#include <system_error>

namespace kc::watchdog {
    using common::StringUtils;
    namespace {
        constexpr const char* logDirectory = "logs";
        constexpr const char* latestName = "latest.log";

        std::string formatTimestamp(std::time_t time) {
            return common::platform::formatLocalTime(
                time, common::platform::FILE_TIMESTAMP_FORMAT);
        }

        std::filesystem::path archivePath(const std::string& timestamp) {
            return common::uniqueArchivePath(logDirectory, timestamp, ".log", '_');
        }
    }

    std::filesystem::path WatchdogLog::directory() {
        return logDirectory;
    }

    std::filesystem::path WatchdogLog::latestFile() {
        return directory() / latestName;
    }

    void WatchdogLog::initialize() {
        std::lock_guard lock(mutex_);

        // Uptime is measured from Watchdog startup so the prefix matches the
        // Engine's [<seconds>/<LEVEL>] console format.
        startNanos_ = common::platform::monotonicNanoseconds();

        std::error_code error;
        std::filesystem::create_directories(directory(), error);
        if (error) {
            std::cerr << formatLine(
                common::ERROR, StringUtils::build("Could not create logs directory: {}", error.message()))
                      << std::endl;
            return;
        }

        rotateLatest();

        file_.open(latestFile(), std::ios::out | std::ios::trunc);
        if (!file_.is_open()) {
            std::cerr << formatLine(common::ERROR, "Could not open logs/latest.log.")
                      << std::endl;
        }
    }

    void WatchdogLog::shutdown() {
        std::lock_guard lock(mutex_);
        if (file_.is_open()) {
            file_.flush();
            file_.close();
        }
    }

    void WatchdogLog::writeStartupHeader(std::string_view applicationName,
                                         std::string_view version) {
        const std::string process =
            StringUtils::build("Watchdog {}", common::platform::currentProcessId());

        std::error_code error;
        const std::filesystem::path absolute =
            std::filesystem::absolute(latestFile(), error);
        const std::string logFile =
            error ? latestFile().string() : absolute.string();

        const common::StartupHeaderInfo info{
            std::string(applicationName),
            std::string(version),
            process,
            common::platform::ipcEndpoint(),
            logFile
        };

        writeBanner(common::formatStartupHeader(info));
    }

    void WatchdogLog::writeBanner(std::string_view banner) {
        std::lock_guard lock(mutex_);

        std::size_t start = 0;
        while (start <= banner.size()) {
            const std::size_t end = banner.find('\n', start);
            const std::size_t length =
                end == std::string_view::npos ? banner.size() - start : end - start;
            const std::string_view line = banner.substr(start, length);

            if (!line.empty()) {
                if (file_.is_open()) {
                    file_.write(line.data(), static_cast<std::streamsize>(line.size()));
                    file_.put('\n');
                    file_.flush();
                }
                std::cout << line << std::endl;
            }

            if (end == std::string_view::npos) break;
            start = end + 1;
        }
    }

    void WatchdogLog::rotateLatest() {
        const std::filesystem::path latest = latestFile();

        std::error_code error;
        if (!std::filesystem::exists(latest, error)) return;

        error.clear();
        const auto created = common::platform::creationTime(latest);
        const std::time_t timestamp = created.value_or(std::time(nullptr));
        const std::filesystem::path archive =
            archivePath(formatTimestamp(timestamp));

        std::filesystem::rename(latest, archive, error);
        if (error) {
            std::cerr << formatLine(
                common::ERROR, StringUtils::build("Could not rotate logs/latest.log: {}", error.message()))
                      << std::endl;
        }
    }

    std::string WatchdogLog::formatLine(common::LogLevel level, std::string_view message) {
        const auto elapsedNs = common::platform::monotonicNanoseconds() - startNanos_;
        const double seconds = static_cast<double>(elapsedNs) / 1000000000.0;

        return StringUtils::build("[{:.3f}/{}] [Watchdog] {}", seconds,
                                   common::logLevelName(level), message);
    }

    void WatchdogLog::info(std::string_view message) {
        writeLine(common::INFO, formatLine(common::INFO, message));
    }

    void WatchdogLog::warn(std::string_view message) {
        writeLine(common::WARN, formatLine(common::WARN, message));
    }

    void WatchdogLog::error(std::string_view message) {
        writeLine(common::ERROR, formatLine(common::ERROR, message));
    }

    void WatchdogLog::writeEngineLine(common::LogLevel level, std::string_view formattedMessage) {
        writeLine(level, formattedMessage);
    }

    void WatchdogLog::writeLine(common::LogLevel level, std::string_view line) {
        std::lock_guard lock(mutex_);

        if (file_.is_open()) {
            file_.write(line.data(), static_cast<std::streamsize>(line.size()));
            file_.put('\n');
            file_.flush();
        }

        if (level == common::WARN || level == common::ERROR) {
            std::cerr << line << std::endl;
        } else {
            std::cout << line << std::endl;
        }
    }

} // namespace kc::watchdog
