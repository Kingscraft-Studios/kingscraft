#pragma once

#include <string>

namespace kc::common {

    struct StartupHeaderInfo {
        std::string applicationName;
        std::string version;
        std::string process;
        std::string ipcEndpoint;
        std::string logFile;
    };

    // Builds the multi-line startup banner. Platform, build and session values
    // are resolved at runtime so every field reflects the running binary.
    std::string formatStartupHeader(const StartupHeaderInfo& info);

} // namespace kc::common
