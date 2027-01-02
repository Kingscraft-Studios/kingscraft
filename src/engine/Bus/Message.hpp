#pragma once
#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>

#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

enum class ThreadName {
    Unknown,
    Engine,
    Renderer,
    Registry,
    Input,
    GameLogic,
    Worker
};

inline constexpr std::size_t kThreadNameCount = static_cast<std::size_t>(ThreadName::Worker) + 1;

constexpr std::size_t threadNameIndex(ThreadName name) noexcept {
    return static_cast<std::size_t>(name);
}

inline constexpr bool isValidThreadName(ThreadName name) noexcept {
    return threadNameIndex(name) < kThreadNameCount;
}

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
    SharedPtr<MessageToken> token;
};

}
