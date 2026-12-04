#pragma once

#include "common/Platform/Process.hpp"

#include <cstdint>

namespace kc::watchdog {

    class GameEngineProcess {
    public:
        static common::platform::ProcessId start(std::int64_t uptimeOriginNs);
        static int waitForExit(common::platform::ProcessId process);
        static bool tryWaitForExit(common::platform::ProcessId process, int& exitCode);
        static int terminateAndWait(common::platform::ProcessId process);
    };

} // namespace kc::watchdog
