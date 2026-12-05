#pragma once
#include "common/FileArchive.hpp"
#include "engine/Util/StringUtils.hpp"
#include "engine/IO/Templates/IOTemplateBase.hpp"

#include <string>
#include <vector>

#include "engine/Util/TimeUtil.hpp"

namespace kc::engine {

    // Persists profiling reports next to the executable. The newest capture is
    // always profiler/latest.txt; every older capture is rotated to
    // profiler/<date>.txt (with a _N suffix on same-day collisions) when the
    // next one is written.
    class ProfilerTemplate final : public IOTemplateBase {
    public:
        explicit ProfilerTemplate(DiskLayer& disk) : IOTemplateBase(disk) {}

        bool saveReport(const std::string& report) {
            const std::string latest = path("latest.txt");

            if (disk_.exists(latest)) {
                const std::string timestamp = TimeUtil::getCurrentFileTimestamp();
                const std::string archived = archivedPath(latest, timestamp);
                disk_.rename(latest, archived);
            }

            return writeBytes(latest, std::vector<char>(report.begin(), report.end()));
        }

        std::string latestPath() const { return path("latest.txt"); }

    private:
        static std::string path(const std::string& filename) {
            return StringUtils::build("{}/{}/{}", DiskLayer::executableDirectory(), DIRECTORY, filename);
        }

        std::string archivedPath(const std::string& latest, const std::string& fallbackTimestamp) const {
            std::string timestamp = fallbackTimestamp;
            if (auto modified = disk_.lastWriteTime(latest))
                timestamp = TimeUtil::formatFileTimestamp(*modified);

            return common::uniqueArchivePath(
                StringUtils::build("{}/{}", DiskLayer::executableDirectory(), DIRECTORY),
                timestamp, ".txt", '_').string();
        }

        static constexpr const char* DIRECTORY = "profiler";
    };
}
