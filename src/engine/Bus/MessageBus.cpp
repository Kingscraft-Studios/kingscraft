#include "engine/Bus/MessageBus.hpp"

#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Util/SharedPtr.hpp"

#include <chrono>
#include <thread>
#include <utility>

#include "engine/Util/Ptr.hpp"

namespace kc::engine {

static Ptr<MessageBus> instance = nullptr;

void MessageBus::Init() {
    if (!instance)
        instance = MakePtr<MessageBus>();
}

void MessageBus::Shutdown() {
    instance.reset();
}

MessageBus& MessageBus::Get() {
    return *instance;
}

MessageBus* MessageBus::TryGet() {
    return instance.get();
}

void MessageBus::subscribe(ThreadName name, SharedPtr<Mailbox> mailbox) {
    std::unique_lock lock(rwMutex_);
    subscribers_[name] = std::move(mailbox);
}

void MessageBus::unsubscribe(ThreadName name) {
    std::unique_lock lock(rwMutex_);
    subscribers_.erase(name);
}

bool MessageBus::send(Message msg) {
    // Already retracted: nothing to deliver. Treat it as accepted so callers
    // do not report a missing mailbox for a message that was intentionally
    // discarded.
    if (msg.token && msg.token->cancelled())
        return true;

    // Central delivery gate: a thread that has joined cannot receive work, so
    // payloads never execute against a stopped subsystem. Registration is RAII
    // (returned by setCurrentThread), so new threads get this for free.
    if (!Runtime::get().isThreadAlive(msg.target))
        return false;

    SharedPtr<Mailbox> mailbox;
    {
        std::shared_lock lock(rwMutex_);
        auto it = subscribers_.find(msg.target);
        if (it == subscribers_.end())
            return false;
        mailbox = it->second.lock();
    }

    if (!mailbox) {
        LogUtils::warn(ThreadName::Engine, "MessageBus", "Unable to send message to target thread. Target isn't subscribed yet!");
        return false;
    }
    mailbox->push(std::move(msg));
    return true;
}

bool MessageBus::send(ThreadName target, std::function<void()> payload,
                      SharedPtr<MessageToken> token) {
    Message msg{
        .target = target,
        .payload = std::move(payload),
        .token = std::move(token)
    };
    return send(std::move(msg));
}

bool MessageBus::retract(ThreadName target, const SharedPtr<MessageToken>& token) {
    if (!token) return false;

    // Set before the lookup so a concurrent send drops the message even if the
    // target has no mailbox by the time we get here.
    token->cancel();

    SharedPtr<Mailbox> mailbox;
    {
        std::shared_lock lock(rwMutex_);
        auto it = subscribers_.find(target);
        if (it == subscribers_.end())
            return false;
        mailbox = it->second.lock();
    }

    if (!mailbox)
        return false;

    mailbox->retract(token);
    return true;
}

bool MessageBus::enqueueRequest(ThreadName target, std::function<void()> payload) {
    constexpr auto retryDelay = std::chrono::microseconds(100);
    constexpr auto timeout = std::chrono::milliseconds(500);

    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start < timeout) {
        // The work is consumed by the first successful send; re-send only on
        // failure, so the payload is still intact for each retry.
        if (send(target, payload))
            return true;
        if (!Runtime::get().isThreadAlive(target))
            return false;   // target has joined; retrying cannot succeed
        std::this_thread::sleep_for(retryDelay);
    }

    LogUtils::warn(ThreadName::Engine, "MessageBus",
        "MessageBus request timed out: target thread not responding");
    return false;
}
} // namespace kc::engine
