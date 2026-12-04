#include "common/Platform/Path.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace kc::common::platform {

    std::string currentExecutablePath() {
        char buffer[MAX_PATH];
        const DWORD length = ::GetModuleFileNameA(nullptr, buffer, MAX_PATH);
        if (length == 0 || length >= MAX_PATH) return {};
        return std::string(buffer, length);
    }

    std::string executableDirectory() {
        const std::string executable = currentExecutablePath();
        if (executable.empty()) return ".";

        const auto separator = executable.find_last_of("\\/");
        if (separator == std::string::npos) return ".";
        return executable.substr(0, separator);
    }

} // namespace kc::common::platform
