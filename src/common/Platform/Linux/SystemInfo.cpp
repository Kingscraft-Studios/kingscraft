#include "common/Platform/SystemInfo.hpp"

#include <sys/utsname.h>

namespace kc::common::platform {

    SystemInfo systemInfo() {
        SystemInfo info{"Linux", "unknown", "unknown"};

        struct utsname name {};
        if (::uname(&name) == 0) {
            info.osName = name.sysname;
            info.osVersion = name.release;
            info.architecture = name.machine;
        }

        return info;
    }

} // namespace kc::common::platform
