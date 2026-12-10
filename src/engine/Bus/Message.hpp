#pragma once
#include <atomic>
#include <functional>
#include <memory>

namespace kc::engine {

enum class ThreadName {
    Unknown,
    Engine,
    Renderer,
    Registry,
    Input,
    GameLogic,
    WorkerPool,
    Worker
};

// Shared cancellation flag for a queued message. The sender keeps the token
// and can retract the message before the target mailbox hands it to its pump.
class MessageToken {
public:
    void cancel() noexcept { cancelled_.store(true, std::memory_order_release); }
    bool cancelled() const noexcept { return cancelled_.load(std::memory_order_acquire); }

private:
    std::atomic<bool> cancelled_{false};
};

struct Message {
    ThreadName target;
    std::function<void()> payload;
    // Null means the message cannot be retracted.
    std::shared_ptr<MessageToken> token;
};

}
