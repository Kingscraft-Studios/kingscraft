#include "common/Platform/FileMetadata.hpp"

#if defined(__linux__) && defined(STATX_BTIME) && defined(_GNU_SOURCE)

#include <fcntl.h>
#include <sys/stat.h>

#endif

#include <chrono>
#include <system_error>

namespace kc::common::platform {

    std::optional<std::time_t> creationTime(const std::filesystem::path& path) {
#if defined(__linux__) && defined(STATX_BTIME) && defined(_GNU_SOURCE)
        struct statx info {};
        if (::statx(AT_FDCWD, path.c_str(), 0, STATX_BTIME, &info) == 0 &&
            (info.stx_mask & STATX_BTIME) != 0) {
            return static_cast<std::time_t>(info.stx_btime.tv_sec);
        }
#endif

        std::error_code error;
        const auto fileTime = std::filesystem::last_write_time(path, error);
        if (error) return std::nullopt;

        const auto systemTime =
            std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                fileTime - std::filesystem::file_time_type::clock::now() +
                std::chrono::system_clock::now());
        return std::chrono::system_clock::to_time_t(systemTime);
    }

} // namespace kc::common::platform
