#pragma once

#include <string>

namespace kc::common::platform {

    // Single logical Watchdog <-> Game Engine endpoint. Linux returns a Unix
    // domain socket path, Windows returns a named pipe path.
    std::string ipcEndpoint();

} // namespace kc::common::platform
