#pragma once

#include <string>

namespace kc::common::platform {

    // Human-readable description of the machine the process is running on.
    struct SystemInfo {
        std::string osName;
        std::string osVersion;
        std::string architecture;
    };

    SystemInfo systemInfo();

} // namespace kc::common::platform
