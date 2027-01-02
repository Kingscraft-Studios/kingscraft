#pragma once
#include <exception>
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <functional>
#include <string>
#include <type_traits>

#include "engine/Bus/Message.hpp"
#include "engine/Bus/Mailbox.hpp"
#include "engine/Bus/RequestHandle.hpp"
#include "../Event/Meta/CurrentThread.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/SharedPtr.hpp"
#include "engine/Util/WeakPtr.hpp"

namespace kc::engine {

class MessageBus {
public:
    static void Init();
    static void Shutdown();
    static MessageBus& Get();
    // Null when the bus has not been initialised or has already shut down.
    static MessageBus* TryGet();

    void subscribe(ThreadName name, SharedPtr<Mailbox> mailbox);
    void unsubscribe(ThreadName name);

    // `token` is optional; when supplied, the message can be retracted before
    // the target mailbox pumps it.
    bool send(ThreadName target, std::function<void()> payload,
              SharedPtr<MessageToken> token = {});

    // Marks the token cancelled and removes the matching message from target's
    // mailbox. Returns false if the target is not currently subscribed.
    bool retract(ThreadName target, const SharedPtr<MessageToken>& token);

    // Enqueues work on `target` and returns a handle to its completion. The
    // result is published through a shared completion slot, not the requester's
    // mailbox, so a waiting caller never has to pump its own mailbox.
    //
    // The work still runs on `target`, so thread-affine operations keep their
    // context. The caller must keep the handle alive; destroying it cancels the
    // request. Use then_on() on threads that must not block.
    template<typename T>
    RequestHandle<T> request(ThreadName target, std::function<T()> work) {
        auto state = MakeSharedPtr<detail::RequestState<T>>();

        auto payload = [state, work = std::move(work)]() mutable {
            if (state->status() == RequestStatus::Cancelled) return;

            try {
                if constexpr (std::is_void_v<T>) {
                    work();
                    state->complete();
                } else {
                    state->complete(work());
                }
            } catch (const std::exception& e) {
                LogUtils::error(ThreadName::Engine, "MessageBus",
                    std::string("MessageBus request work threw: ") + e.what());
                state->fail(std::string("work threw: ") + e.what());
            } catch (...) {
                LogUtils::error(ThreadName::Engine, "MessageBus",
                    "MessageBus request work threw an unknown exception");
                state->fail("work threw an unknown exception");
            }
        };

        // Same-thread request: the target is this thread, so queueing would
        // deadlock any wait(). The context is already correct, so run inline.
        if (currentThread() != ThreadName::Unknown && currentThread() == target) {
            payload();
            return RequestHandle<T>(std::move(state), true);
        }

        const bool enqueued = enqueueRequest(target, std::move(payload));
        if (!enqueued)
            state->fail("target thread did not accept the request");

        return RequestHandle<T>(std::move(state), enqueued);
    }

private:
    bool send(Message msg);

    // Retries until the target's mailbox accepts the work or the timeout
    // expires. Kept out of the template so the retry policy lives in one place.
    bool enqueueRequest(ThreadName target, std::function<void()> payload);

    std::shared_mutex rwMutex_;
    std::unordered_map<ThreadName, WeakPtr<Mailbox>> subscribers_;
};

} // namespace kc::engine
