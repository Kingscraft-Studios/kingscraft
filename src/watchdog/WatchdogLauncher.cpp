#include "watchdog/WatchdogLauncher.hpp"
#include "common/StringUtils.hpp"
#include "common/Versions.hpp"
#include "engine/Core/Config/Constants.hpp"
#include "watchdog/GameEngineProcess.hpp"
#include "common/Platform/Ipc.hpp"
#include "watchdog/Watchdog.hpp"
#include "watchdog/WatchdogLog.hpp"

#include <KCLink/KCLink.hpp>

#include <exception>
#include <string>

namespace kc::watchdog {
    using common::StringUtils;
    int WatchdogLauncher::run() {
        const std::string ipcPath = common::platform::ipcEndpoint();

        WatchdogLog::initialize();
        WatchdogLog::writeStartupHeader(engine::ENGINE_NAME, common::Versions::ENGINE_VERSION);

        link::Server server;
        try {
            server.start(ipcPath);
        } catch (const std::exception& error) {
            WatchdogLog::error(StringUtils::build("Could not start IPC server: {}", error.what()));
            WatchdogLog::shutdown();
            return 1;
        }

        WatchdogLog::info("Starting Game Engine...");
        common::platform::ProcessId process = common::platform::invalidProcessId;
        try {
            process = GameEngineProcess::start(WatchdogLog::startTime());
        } catch (const std::exception& error) {
            WatchdogLog::error(StringUtils::build("Could not start Game Engine: {}", error.what()));
            server.stop();
            WatchdogLog::shutdown();
            return 1;
        }

        int exitCode = 1;
        try {
            Watchdog watchdog;
            exitCode = watchdog.run(server, process);
        } catch (const std::exception& error) {
            WatchdogLog::error(StringUtils::build("Watchdog failure: {}", error.what()));
            GameEngineProcess::terminateAndWait(process);
            exitCode = 1;
        }

        server.stop();
        WatchdogLog::info(StringUtils::build("Game Engine stopped with exit code {}",
                          exitCode));
        WatchdogLog::shutdown();
        return exitCode;
    }
}
