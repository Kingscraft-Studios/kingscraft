#pragma once

#include <KCLink/Export.hpp>
#include <KCLink/Message.hpp>

#include <functional>
#include <memory>

namespace kc::link {

    class Connection;
    class Server;
    class ProcessWatcher;

    namespace detail {
        struct EventLoopCore;
    }

    enum class DisconnectReason {
        Graceful,
        PeerLost
    };

    // Platform event dispatcher. run() blocks until quit() is called.
    // watch() may be called before run(); it only registers handlers. Bytes
    // that arrive beforehand are buffered by the Connection and delivered as
    // soon as run() starts dispatching. Watched objects must outlive the loop.
    class EventLoop {
    public:
        using MessageHandler = std::function<void(Connection&, const Message&)>;
        using RequestHandler = std::function<void(Connection&, RequestId, const Message&)>;
        using DisconnectHandler = std::function<void(Connection&, DisconnectReason)>;
        using AcceptHandler = std::function<void(Connection)>;
        using ProcessExitHandler = std::function<void()>;
        using Task = std::function<void()>;

        KCLINK_API EventLoop();
        KCLINK_API ~EventLoop();

        EventLoop(const EventLoop&) = delete;
        EventLoop& operator=(const EventLoop&) = delete;

        KCLINK_API void watch(Connection& connection, MessageHandler onMessage,
                              DisconnectHandler onDisconnect);
        KCLINK_API void watch(Connection& connection, MessageHandler onMessage,
                              RequestHandler onRequest, DisconnectHandler onDisconnect);
        KCLINK_API void watch(Server& server, AcceptHandler onAccept);
        KCLINK_API void watch(ProcessWatcher& process, ProcessExitHandler onExit);

        // Queues a task to run on the loop thread and wakes the loop. Safe to
        // call from any thread; use it to hand worker results back to a
        // Connection so all sends stay on one thread.
        KCLINK_API void post(Task task);

        KCLINK_API void run();
        KCLINK_API void quit() noexcept;

    private:
        std::unique_ptr<detail::EventLoopCore> impl;
    };

}
