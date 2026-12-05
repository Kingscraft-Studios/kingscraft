#include "watchdog/Watchdog.hpp"
#include "common/StringUtils.hpp"

#include "watchdog/GameEngineProcess.hpp"
#include "common/IPC/KCLinkMessage.hpp"
#include "common/IPC/Messages/ControlMessages.hpp"
#include "common/IPC/Messages/LogMessage.hpp"
#include "watchdog/WatchdogLog.hpp"

#include <KCLink/KCLink.hpp>

#include <sys/types.h>

#include <memory>
#include <string>
#include <utility>

namespace kc::watchdog {
    using common::StringUtils;

    struct Watchdog::Context {
        link::EventLoop loop;
        std::unique_ptr<link::Connection> connection;
        common::platform::ProcessId process = common::platform::invalidProcessId;
        bool connectionAccepted = false;
        bool connectionClosed = false;
        bool childExited = false;
        link::DisconnectReason reason = link::DisconnectReason::PeerLost;
        int exitCode = 1;
    };

    int Watchdog::run(link::Server& server, common::platform::ProcessId engineProcess) {
        Context context;
        context.process = engineProcess;

        // KCLink still exposes the native pid_t type; convert only at that API
        // boundary so the rest of the game uses common::platform::ProcessId.
        link::ProcessWatcher processWatcher(static_cast<pid_t>(engineProcess));
        context.loop.watch(processWatcher, [&context]() { onProcessExit(context); });
        context.loop.watch(server, [&context](link::Connection connection) {
            onConnectionAccepted(context, std::move(connection), context.process);
        });

        context.loop.run();
        return context.exitCode;
    }

    void Watchdog::onProcessExit(Context& context) {
        context.exitCode = GameEngineProcess::waitForExit(context.process);

        if (!context.connectionAccepted) {
            WatchdogLog::error("Game Engine exited before connecting.");
            context.connectionClosed = true;
        } else if (!context.connectionClosed) {
            WatchdogLog::error("Game Engine exited without disconnecting from KCLink.");
            context.connectionClosed = true;
        }

        context.childExited = true;
        stopWhenDone(context);
    }

    void Watchdog::onConnectionAccepted(Context& context, link::Connection connection,
                                        common::platform::ProcessId expectedProcess) {
        if (context.connectionAccepted) {
            WatchdogLog::warn("Rejected a second IPC connection.");
            connection.abort();
            return;
        }
        if (static_cast<common::platform::ProcessId>(connection.peerProcessId()) !=
            expectedProcess) {
            WatchdogLog::warn("Rejected an IPC connection from another process.");
            connection.abort();
            return;
        }

        context.connection = std::make_unique<link::Connection>(std::move(connection));
        context.connectionAccepted = true;
        context.loop.watch(*context.connection,
            [&context](link::Connection&, const link::Message& message) {
                onMessage(context, message);
            },
            [&context](link::Connection& connection, link::RequestId requestId,
                       const link::Message& request) {
                onRequest(context, connection, requestId, request);
            },
            [&context](link::Connection&, link::DisconnectReason reason) {
                onDisconnect(context, reason);
            });
    }

    void Watchdog::onMessage(Context& context, const link::Message& message) {
        const common::ipc::KCLinkMessage::Ptr decoded =
            common::ipc::KCLinkMessage::fromLinkMessage(message);
        if (!decoded) {
            WatchdogLog::warn("Dropped unknown or malformed KCLink message.");
            return;
        }

        if (const auto* log = decoded->as<common::ipc::LogMessage>()) {
            WatchdogLog::writeEngineLine(log->level(), log->formattedMessage());
            return;
        }

        WatchdogLog::warn(StringUtils::build("Unexpected message from Game Engine: {}",
                          decoded->typeName()));
    }

    void Watchdog::onRequest(Context& context, link::Connection& connection,
                             link::RequestId requestId, const link::Message& request) {
        (void)context;

        const common::ipc::KCLinkMessage::Ptr decoded =
            common::ipc::KCLinkMessage::fromLinkMessage(request);
        if (!decoded) {
            WatchdogLog::warn("Dropped unknown or malformed KCLink request.");
            return;
        }

        if (decoded->typeName() == common::ipc::PingMessage::kTypeName) {
            connection.sendResponse(requestId, common::ipc::PongMessage{}.toLinkMessage());
            return;
        }

        WatchdogLog::warn(StringUtils::build("Unexpected request from Game Engine: {}",
                          decoded->typeName()));
    }

    void Watchdog::onDisconnect(Context& context, link::DisconnectReason reason) {
        context.reason = reason;
        if (reason == link::DisconnectReason::Graceful) {
            WatchdogLog::info("Game Engine disconnected gracefully.");
        } else {
            WatchdogLog::error("Game Engine connection lost abruptly (crash or kill).");
        }

        context.connectionClosed = true;
        stopWhenDone(context);
    }

    void Watchdog::stopWhenDone(Context& context) {
        if (context.connectionClosed && context.childExited)
            context.loop.quit();
    }

} // namespace kc::watchdog
