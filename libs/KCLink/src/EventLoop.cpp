#include <KCLink/EventLoop.hpp>

#include "internal/ConnectionCore.hpp"
#include "internal/EventLoopCore.hpp"
#include "internal/ProcessCore.hpp"
#include "internal/ServerCore.hpp"
#include "internal/Unix/UniqueFd.hpp"

#include <utility>

namespace kc::link {

    EventLoop::EventLoop() : impl(std::make_unique<detail::EventLoopCore>()) {}
    EventLoop::~EventLoop() = default;

    void EventLoop::watch(Connection& connection, MessageHandler onMessage,
                          DisconnectHandler onDisconnect) {
        watch(connection, std::move(onMessage), RequestHandler(), std::move(onDisconnect));
    }

    void EventLoop::watch(Connection& connection, MessageHandler onMessage,
                          RequestHandler onRequest, DisconnectHandler onDisconnect) {
        impl->watchConnection(connection, connection.core(),
                              std::move(onMessage), std::move(onRequest),
                              std::move(onDisconnect));
    }

    void EventLoop::watch(Server& server, AcceptHandler onAccept) {
        impl->watchServer(server, server.core(),
            [](detail::UniqueFd fd) {
                return Connection(std::make_unique<detail::ConnectionCore>(std::move(fd)));
            },
            std::move(onAccept));
    }

    void EventLoop::watch(ProcessWatcher& process, ProcessExitHandler onExit) {
        impl->watchProcess(process, process.core(), std::move(onExit));
    }

    void EventLoop::post(Task task) { impl->post(std::move(task)); }

    void EventLoop::run() { impl->run(); }

    void EventLoop::quit() noexcept { impl->quit(); }

}
