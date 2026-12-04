#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace kc::common::platform {

    // Native process identifier. Linux: pid_t, Windows: DWORD.
    using ProcessId = std::int64_t;
    inline constexpr ProcessId invalidProcessId = -1;

    // Identifier of the calling process.
    ProcessId currentProcessId() noexcept;

    // Spawns a new process. args[0] is the executable on both platforms.
    ProcessId spawn(const std::string& executable,
                    const std::vector<std::string>& args);

    // Blocks until the process exits and returns its exit code.
    int waitForExit(ProcessId process);

    // Non-blocking wait. Returns true and sets exitCode when the process has
    // exited, false when it is still running.
    bool tryWaitForExit(ProcessId process, int& exitCode);

    // Requests graceful termination, waits briefly, then force-kills if needed.
    int terminateAndWait(ProcessId process);

} // namespace kc::common::platform
