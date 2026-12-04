#include "engine/Bus/MessageBus.hpp"

namespace kc::engine {

static std::unique_ptr<MessageBus> instance = nullptr;

void MessageBus::Init() {
    if (!instance)
        instance = std::make_unique<MessageBus>();
}

void MessageBus::Shutdown() {
    instance.reset();
}

MessageBus& MessageBus::Get() {
    return *instance;
}

void MessageBus::subscribe(ThreadName name, std::shared_ptr<Mailbox> mailbox) {
    std::unique_lock lock(rwMutex_);
    subscribers_[name] = std::move(mailbox);
}

void MessageBus::unsubscribe(ThreadName name) {
    std::unique_lock lock(rwMutex_);
    subscribers_.erase(name);
}

bool MessageBus::send(Message msg) {
    std::shared_lock lock(rwMutex_);
    auto it = subscribers_.find(msg.target);
    if (it == subscribers_.end())
        return false;
    auto mailbox = it->second.lock();
    if (!mailbox) {
        LogUtils::warn(ThreadName::Engine, "MessageBus", "Unable to send message to target thread. Target isn't subscribed yet!");
        return false;
    }
    mailbox->push(std::move(msg));
    return true;
}

bool MessageBus::send(ThreadName target, std::function<void()> payload) {
    Message msg{
        .target = target,
        .payload = std::move(payload)
    };
    return send(std::move(msg));
}
} // namespace kc::engine
