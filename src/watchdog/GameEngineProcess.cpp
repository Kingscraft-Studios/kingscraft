#include "watchdog/GameEngineProcess.hpp"
#include "common/StringUtils.hpp"

#include "common/Platform/Ipc.hpp"
#include "common/Platform/Path.hpp"
#include "watchdog/WatchdogLog.hpp"

#include <exception>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace kc::watchdog {
    using common::StringUtils;
    namespace {
        void logError(const char* action, const std::system_error& error) {
            WatchdogLog::error(StringUtils::build("{}: {}", action, error.what()));
        }
    }

    common::platform::ProcessId GameEngineProcess::start(std::int64_t uptimeOriginNs) {
        const std::string executable = common::platform::currentExecutablePath();
        if (executable.empty()) {
            throw std::runtime_error("Could not locate the running executable");
        }

        const std::vector<std::string> arguments = {
            executable,
            "--gamengine",
            StringUtils::build("--ipcfile={}", common::platform::ipcEndpoint()),
            StringUtils::build("--uptimeorigin={}", uptimeOriginNs)
        };

        return common::platform::spawn(executable, arguments);
    }

    int GameEngineProcess::waitForExit(common::platform::ProcessId process) {
        try {
            return common::platform::waitForExit(process);
        } catch (const std::system_error& error) {
            logError("Could not wait for game engine", error);
            return 1;
        }
    }

    bool GameEngineProcess::tryWaitForExit(common::platform::ProcessId process, int& exitCode) {
        return common::platform::tryWaitForExit(process, exitCode);
    }

    int GameEngineProcess::terminateAndWait(common::platform::ProcessId process) {
        try {
            return common::platform::terminateAndWait(process);
        } catch (const std::system_error& error) {
            logError("Could not stop game engine", error);
            return 1;
        }
    }

} // namespace kc::watchdog
