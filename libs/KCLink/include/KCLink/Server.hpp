#pragma once

#include <KCLink/Export.hpp>

#include <memory>
#include <string>

namespace kc::link {

    namespace detail {
        struct ServerCore;
    }

    class EventLoop;

    // A listening endpoint. Lifecycle is public; accepting and dispatching
    // connections is driven by EventLoop.
    class Server {
    public:
        KCLINK_API Server() noexcept;
        KCLINK_API ~Server();

        Server(const Server&) = delete;
        Server& operator=(const Server&) = delete;

        KCLINK_API void start(const std::string& socketPath);
        KCLINK_API bool isRunning() const noexcept;
        KCLINK_API void stop() noexcept;

    private:
        detail::ServerCore& core() noexcept;
        const detail::ServerCore& core() const noexcept;

        std::unique_ptr<detail::ServerCore> core_;

        friend class EventLoop;
    };

}
