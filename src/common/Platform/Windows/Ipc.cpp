#include "common/Platform/Ipc.hpp"

namespace kc::common::platform {

    std::string ipcEndpoint() {
        return "\\\\.\\pipe\\kingscraft";
    }

} // namespace kc::common::platform
