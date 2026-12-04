#pragma once

#include <string>

namespace kc::common::platform {

    // Absolute path of the running executable, or empty on failure.
    std::string currentExecutablePath();

    // Directory containing the running executable, or "." on failure.
    std::string executableDirectory();

} // namespace kc::common::platform
