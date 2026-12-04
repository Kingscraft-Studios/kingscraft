#pragma once

#include <KCLink/EventLoop.hpp>
#include <KCLink/Message.hpp>
#include <KCLink/Server.hpp>

#include "common/Platform/Process.hpp"

namespace kc::watchdog {

    class Watchdog {
    public:
        int run(link::Server& server, common::platform::ProcessId engineProcess);

    private:
        struct Context;

        static void onProcessExit(Context& context);
        static void onConnectionAccepted(Context& context, link::Connection connection,
                                         common::platform::ProcessId expectedProcess);
        static void onMessage(Context& context, const link::Message& message);
        static void onRequest(Context& context, link::Connection& connection,
                              link::RequestId requestId, const link::Message& request);
        static void onDisconnect(Context& context, link::DisconnectReason reason);
        static void stopWhenDone(Context& context);
    };

} // namespace kc::watchdog
