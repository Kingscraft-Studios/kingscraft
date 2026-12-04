#pragma once
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <functional>
#include <condition_variable>
#include <chrono>
#include <type_traits>

#include "engine/Bus/Message.hpp"
#include "engine/Bus/Mailbox.hpp"
#include "engine/Util/LogUtils.hpp"

namespace kc::engine {

class MessageBus {
public:
    static void Init();
    static void Shutdown();
    static MessageBus& Get();

    void subscribe(ThreadName name, std::shared_ptr<Mailbox> mailbox);
    void unsubscribe(ThreadName name);

    bool send(ThreadName target, std::function<void()> payload);

    // Enqueues work on `target` and delivers the result to `replyTo`.
    // Returns true when the work was enqueued, false when the target did not
    // accept it before the timeout (the callback is then never invoked).
    template<typename T>
    bool request(ThreadName target, std::function<T()> work, ThreadName replyTo, std::function<void(T)> callback) {
        auto payload = std::make_shared<std::function<void()>>([work = std::move(work), replyTo, callback = std::move(callback)]() mutable {
            if constexpr (std::is_void_v<T>) {
                work();
                MessageBus::Get().send(replyTo, [cb = std::move(callback)]() {
                    cb();
                });
            } else {
                auto result = work();
                MessageBus::Get().send(replyTo, [cb = std::move(callback), r = std::move(result)]() mutable {
                    cb(std::move(r));
                });
            }
        });

        constexpr auto retryDelay = std::chrono::microseconds(100);
        constexpr auto timeout = std::chrono::milliseconds(500);

        const auto start = std::chrono::steady_clock::now();
        while (std::chrono::steady_clock::now() - start < timeout) {
            if (send(target, [payload]() { (*payload)(); }))
                return true;
            std::this_thread::sleep_for(retryDelay);
        }
        LogUtils::warn(ThreadName::Engine, "MessageBus", "MessageBus request timed out: target thread not responding");
        return false;
    }

private:
    bool send(Message msg);

    std::shared_mutex rwMutex_;
    std::unordered_map<ThreadName, std::weak_ptr<Mailbox>> subscribers_;
};

}
