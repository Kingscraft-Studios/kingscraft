#include "engine/Bus/RequestHandle.hpp"

#include "engine/Bus/MessageBus.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

namespace detail {

bool postToThread(ThreadName target, std::function<void()> payload,
                  SharedPtr<MessageToken> token) {
    return MessageBus::Get().send(target, std::move(payload), std::move(token));
}

void retractFromThread(ThreadName target, const SharedPtr<MessageToken>& token) noexcept {
    if (!token) return;

    // Mark it first so a racing push drops the payload even if the bus or the
    // target mailbox is already gone. Pop also checks the flag, so failure to
    // remove the entry eagerly is safe.
    token->cancel();

    if (auto* bus = MessageBus::TryGet()) {
        try {
            bus->retract(target, token);
        } catch (...) {
            // Token is already cancelled; the mailbox will skip the message.
        }
    }
}

} // namespace detail

} // namespace kc::engine
