#include "common/Platform/FileMetadata.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <chrono>
#include <cstdint>

namespace kc::common::platform {
    namespace {
        std::optional<std::time_t> lastWriteTime(const std::filesystem::path& path) {
            std::error_code error;
            const auto fileTime = std::filesystem::last_write_time(path, error);
            if (error) return std::nullopt;

            const auto systemTime =
                std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    fileTime - std::filesystem::file_time_type::clock::now() +
                    std::chrono::system_clock::now());
            return std::chrono::system_clock::to_time_t(systemTime);
        }
    }

    std::optional<std::time_t> creationTime(const std::filesystem::path& path) {
        HANDLE handle = ::CreateFileW(path.wstring().c_str(), GENERIC_READ,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) return lastWriteTime(path);

        FILETIME created{};
        const BOOL okay = ::GetFileTime(handle, &created, nullptr, nullptr);
        ::CloseHandle(handle);
        if (okay == FALSE) return lastWriteTime(path);

        ULARGE_INTEGER value{};
        value.LowPart = created.dwLowDateTime;
        value.HighPart = created.dwHighDateTime;

        // FILETIME is 100ns ticks since 1601-01-01; Unix epoch is 1970-01-01.
        constexpr std::uint64_t unixEpochOffset = 116444736000000000ULL;
        if (value.QuadPart < unixEpochOffset) return lastWriteTime(path);

        return static_cast<std::time_t>(
            (value.QuadPart - unixEpochOffset) / 10000000ULL);
    }

} // namespace kc::common::platform
