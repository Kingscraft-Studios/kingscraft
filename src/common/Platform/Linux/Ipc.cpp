#include "common/Platform/Ipc.hpp"

namespace kc::common::platform {

    std::string ipcEndpoint() {
        return "/tmp/kingscraft.sock";
    }

} // namespace kc::common::platform
