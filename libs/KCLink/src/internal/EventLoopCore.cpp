#include "internal/EventLoopCore.hpp"

#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <cerrno>
#include <system_error>
#include <utility>
#include <vector>

#ifndef EPOLLRDHUP
#define EPOLLRDHUP 0x2000
#endif

namespace kc::link::detail {

    EventLoopCore::EventLoopCore() {
        epollHandle = ::epoll_create1(EPOLL_CLOEXEC);
        if (epollHandle < 0)
            throw std::system_error(errno, std::generic_category(), "epoll_create1");

        wakeHandle = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        if (wakeHandle < 0) {
            const int error = errno;
            ::close(epollHandle);
            epollHandle = -1;
            throw std::system_error(error, std::generic_category(), "eventfd");
        }

        epoll_event event{};
        event.events = EPOLLIN;
        event.data.fd = wakeHandle;
        if (::epoll_ctl(epollHandle, EPOLL_CTL_ADD, wakeHandle, &event) < 0) {
            const int error = errno;
            ::close(wakeHandle);
            ::close(epollHandle);
            wakeHandle = -1;
            epollHandle = -1;
            throw std::system_error(error, std::generic_category(), "epoll_ctl");
        }

        wakeTarget = std::make_shared<WakeTarget>(wakeHandle);
    }

    EventLoopCore::~EventLoopCore() {
        if (wakeHandle >= 0) ::close(wakeHandle);
        if (epollHandle >= 0) ::close(epollHandle);
    }

    void EventLoopCore::wake() noexcept {
        if (wakeTarget) wakeTarget->wake();
    }

    void EventLoopCore::drainWake() noexcept {
        std::uint64_t value = 0;
        while (::read(wakeHandle, &value, sizeof(value)) > 0) {}
    }

    void EventLoopCore::post(Task task) {
        {
            std::lock_guard lock(taskMutex);
            tasks.push_back(std::move(task));
        }
        wake();
    }

    void EventLoopCore::processTasks() {
        std::deque<Task> pending;
        {
            std::lock_guard lock(taskMutex);
            pending.swap(tasks);
        }
        for (auto& task : pending) {
            if (task) task();
        }
    }

    void EventLoopCore::add(int descriptor, std::uint32_t events, Watch watch) {
        const auto existing = watches.find(descriptor);
        const int operation = existing == watches.end() ? EPOLL_CTL_ADD : EPOLL_CTL_MOD;

        epoll_event event{};
        event.events = events;
        event.data.fd = descriptor;
        if (::epoll_ctl(epollHandle, operation, descriptor, &event) < 0)
            throw std::system_error(errno, std::generic_category(), "epoll_ctl");

        watches[descriptor] = std::move(watch);
    }

    void EventLoopCore::remove(int descriptor) noexcept {
        ::epoll_ctl(epollHandle, EPOLL_CTL_DEL, descriptor, nullptr);
        watches.erase(descriptor);
    }

    void EventLoopCore::watchConnection(Connection& owner, ConnectionCore& core,
                                        MessageHandler onMessage,
                                        RequestHandler onRequest,
                                        DisconnectHandler onDisconnect) {
        Watch watch;
        watch.kind = Kind::Connection;
        watch.connection = &owner;
        watch.connectionCore = &core;
        watch.onMessage = std::move(onMessage);
        watch.onRequest = std::move(onRequest);
        watch.onDisconnect = std::move(onDisconnect);

        core.attachWakeTarget(wakeTarget);

        std::uint32_t events = EPOLLIN | EPOLLHUP | EPOLLERR | EPOLLRDHUP;
        if (core.hasPendingWrite()) events |= EPOLLOUT;
        add(core.handle(), events, std::move(watch));
    }

    void EventLoopCore::watchServer(Server& owner, ServerCore& core,
                                    ConnectionFactory factory, AcceptHandler onAccept) {
        Watch watch;
        watch.kind = Kind::Server;
        watch.server = &owner;
        watch.serverCore = &core;
        watch.connectionFactory = std::move(factory);
        watch.onAccept = std::move(onAccept);
        add(core.handle(), EPOLLIN | EPOLLHUP | EPOLLERR, std::move(watch));
    }

    void EventLoopCore::watchProcess(ProcessWatcher& owner, ProcessCore& core,
                                     ProcessExitHandler onExit) {
        Watch watch;
        watch.kind = Kind::Process;
        watch.process = &owner;
        watch.processCore = &core;
        watch.onExit = std::move(onExit);
        add(core.handle(), EPOLLIN | EPOLLHUP | EPOLLERR, std::move(watch));
    }

    void EventLoopCore::refreshConnectionEvents(int descriptor, const Watch& watch,
                                                const ConnectionCore& core) {
        std::uint32_t events = EPOLLIN | EPOLLHUP | EPOLLERR | EPOLLRDHUP;
        if (core.hasPendingWrite()) events |= EPOLLOUT;
        add(descriptor, events, watch);
    }

    void EventLoopCore::refreshAllConnectionEvents() {
        std::vector<std::pair<int, Watch>> connections;
        std::vector<int> stale;
        for (const auto& [descriptor, watch] : watches) {
            if (watch.kind != Kind::Connection) continue;
            if (watch.connectionCore->isOpen()) connections.emplace_back(descriptor, watch);
            else stale.push_back(descriptor);
        }
        for (int descriptor : stale) remove(descriptor);
        for (const auto& [descriptor, watch] : connections) {
            refreshConnectionEvents(descriptor, watch, *watch.connectionCore);
        }
    }

    void EventLoopCore::dispatchConnection(int descriptor, std::uint32_t events,
                                           const Watch& watch) {
        ConnectionCore& core = *watch.connectionCore;

        const auto disconnect = [&](DisconnectReason reason) {
            remove(descriptor);
            core.clearPendingRequests();
            if (reason == DisconnectReason::PeerLost) core.abort();
            if (watch.onDisconnect) watch.onDisconnect(*watch.connection, reason);
        };

        if (!core.isOpen()) {
            remove(descriptor);
            return;
        }

        if (events & EPOLLOUT) {
            try {
                const bool flushed = core.flushPendingWrite();
                if (flushed && core.consumeCloseAfterFlush()) {
                    core.abort();
                    remove(descriptor);
                    return;
                }
            } catch (...) {
                core.abort();
                disconnect(DisconnectReason::PeerLost);
                return;
            }
        }

        if (events & EPOLLIN) {
            try {
                bool keepReading = true;
                while (keepReading && core.isOpen()) {
                    Message message;
                    switch (core.tryReceive(message)) {
                        case ReceiveStatus::Message:
                            if (message.kind() == MessageKind::Response) {
                                core.handleResponse(message);
                            } else if (message.kind() == MessageKind::Request) {
                                if (watch.onRequest)
                                    watch.onRequest(*watch.connection, message.requestId(), message);
                                else if (watch.onMessage)
                                    watch.onMessage(*watch.connection, message);
                            } else if (watch.onMessage) {
                                watch.onMessage(*watch.connection, message);
                            }
                            break;
                        case ReceiveStatus::GracefulClose:
                            disconnect(DisconnectReason::Graceful);
                            return;
                        case ReceiveStatus::PeerLost:
                            disconnect(DisconnectReason::PeerLost);
                            return;
                        case ReceiveStatus::WouldBlock:
                            keepReading = false;
                            break;
                    }
                }
            } catch (...) {
                core.abort();
                disconnect(DisconnectReason::PeerLost);
                return;
            }
        }

        if (!core.isOpen()) {
            remove(descriptor);
            return;
        }

        if (events & (EPOLLHUP | EPOLLERR | EPOLLRDHUP)) {
            core.abort();
            disconnect(DisconnectReason::PeerLost);
            return;
        }

        refreshConnectionEvents(descriptor, watch, core);
    }

    void EventLoopCore::dispatchServer(const Watch& watch) {
        ServerCore& core = *watch.serverCore;
        while (auto descriptor = core.tryAcceptFd()) {
            if (watch.onAccept)
                watch.onAccept(watch.connectionFactory(std::move(*descriptor)));
        }
    }

    void EventLoopCore::dispatchProcess(int descriptor, const Watch& watch) {
        std::uint64_t value = 0;
        while (::read(descriptor, &value, sizeof(value)) > 0) {}
        remove(descriptor);
        if (watch.onExit) watch.onExit();
        (void)watch.process;
        (void)watch.processCore;
    }

    void EventLoopCore::run() {
        drainWake();
        processTasks();
        refreshAllConnectionEvents();

        std::vector<epoll_event> events(64);
        while (!quitRequested.exchange(false)) {
            const int count = ::epoll_wait(epollHandle, events.data(),
                                           static_cast<int>(events.size()), -1);
            if (count < 0) {
                if (errno == EINTR) continue;
                throw std::system_error(errno, std::generic_category(), "epoll_wait");
            }

            for (int index = 0; index < count; ++index) {
                const int descriptor = events[index].data.fd;
                const std::uint32_t flags = events[index].events;

                if (descriptor == wakeHandle) {
                    drainWake();
                    processTasks();
                    refreshAllConnectionEvents();
                    continue;
                }

                const auto entry = watches.find(descriptor);
                if (entry == watches.end()) continue;
                const Watch watch = entry->second;

                switch (watch.kind) {
                    case Kind::Connection:
                        dispatchConnection(descriptor, flags, watch);
                        break;
                    case Kind::Server:
                        dispatchServer(watch);
                        break;
                    case Kind::Process:
                        dispatchProcess(descriptor, watch);
                        break;
                }
            }
        }
    }

    void EventLoopCore::quit() noexcept {
        quitRequested.store(true);
        if (wakeHandle < 0) return;
        wake();
    }

}
