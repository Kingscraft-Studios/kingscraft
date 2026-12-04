#include "common/Platform/Path.hpp"

#include <unistd.h>

#include <filesystem>
#include <system_error>

namespace kc::common::platform {

    std::string currentExecutablePath() {
        std::error_code error;
        const auto resolved = std::filesystem::read_symlink("/proc/self/exe", error);
        if (!error && !resolved.empty()) return resolved.string();

        char buffer[4096];
        const ssize_t count = ::readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
        if (count > 0) {
            buffer[count] = '\0';
            return std::string(buffer);
        }
        return {};
    }

    std::string executableDirectory() {
        const std::string executable = currentExecutablePath();
        if (!executable.empty()) {
            return std::filesystem::path(executable).parent_path().string();
        }

        std::error_code error;
        const auto current = std::filesystem::current_path(error);
        return error ? std::string(".") : current.string();
    }

} // namespace kc::common::platform
