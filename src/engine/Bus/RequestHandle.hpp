#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include "engine/Bus/Message.hpp"
#include "engine/Bus/RequestState.hpp"
#include "engine/Bus/RequestStatus.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

namespace detail {

// `std::function<void(T)>` is ill-formed when T is void (a parameter pack
// containing void), so the void case uses the no-argument form.
template<typename T>
struct SuccessFunction {
    using type = std::function<void(T)>;
};

template<>
struct SuccessFunction<void> {
    using type = std::function<void()>;
};

// Posts a self-contained payload onto target's mailbox. The payload is built
// by the completing thread, but only runs when the owning thread pumps.
// Returns false when target has no live mailbox (unsubscribed/shut down).
// `token` lets the holder retract the message before it is pumped.
bool postToThread(ThreadName target, std::function<void()> payload,
                  SharedPtr<MessageToken> token = {});

// Cancels `token` and removes any queued message carrying it from target's
// mailbox. Safe to call after the mailbox or MessageBus is gone. Never throws:
// the cancelled token alone guarantees the mailbox skips the message.
void retractFromThread(ThreadName target, const SharedPtr<MessageToken>& token) noexcept;

} // namespace detail

// Move-only RAII handle to an in-flight request. The handle is the sole owner
// of the request state: destroying a live handle cancels the request, and the
// state dies with it once the queued work has run.
//
// Exactly one consumer is allowed per request: either a then_on() continuation
// or one blocking get()/get_for(). A second consumer throws RequestError.
template<typename T>
class RequestHandle final {
public:
    using SuccessCallback = typename detail::SuccessFunction<T>::type;
    using FailureCallback = std::function<void(RequestStatus, const std::string&)>;

    RequestHandle() = default;

    explicit RequestHandle(SharedPtr<detail::RequestState<T>> state, bool enqueued = true)
        : state_(std::move(state)), enqueued_(enqueued) {}

    ~RequestHandle() { cancel(); }

    RequestHandle(RequestHandle&& other) noexcept
        : state_(std::move(other.state_)),
          enqueued_(other.enqueued_),
          replyTo_(other.replyTo_),
          replyToken_(std::move(other.replyToken_)) {
        other.enqueued_ = false;
        other.replyTo_ = ThreadName::Unknown;
    }

    RequestHandle& operator=(RequestHandle&& other) noexcept {
        if (this != &other) {
            cancel();
            state_ = std::move(other.state_);
            enqueued_ = other.enqueued_;
            replyTo_ = other.replyTo_;
            replyToken_ = std::move(other.replyToken_);
            other.enqueued_ = false;
            other.replyTo_ = ThreadName::Unknown;
        }
        return *this;
    }

    RequestHandle(const RequestHandle&) = delete;
    RequestHandle& operator=(const RequestHandle&) = delete;

    // True when the target accepted the work. When false, wait()/get() fail
    // immediately and no callback ever runs.
    bool enqueued() const { return enqueued_; }

    bool isReady() const { return state_ && state_->isReady(); }

    RequestStatus status() const {
        return state_ ? state_->status() : RequestStatus::Cancelled;
    }

    // Blocks until the request settles. Safe on worker/build threads, NOT on a
    // thread that must keep pumping (Renderer/Input/GameLogic) - use then_on()
    // there, or wait_for() with a bounded budget.
    bool wait() { return state_ && state_->wait(); }

    template<typename Rep, typename Period>
    bool wait_for(const std::chrono::duration<Rep, Period>& timeout) {
        return state_ && state_->wait_for(timeout);
    }

    T get() {
        if (!state_) throw RequestError("request handle is empty");
        state_->wait();
        return state_->take();
    }

    template<typename Rep, typename Period>
    T get_for(const std::chrono::duration<Rep, Period>& timeout) {
        if (!state_) throw RequestError("request handle is empty");
        // take() distinguishes timeout ("still pending") from failure/cancel.
        state_->wait_for(timeout);
        return state_->take();
    }

    // Registers the single continuation. Success and failure are both posted
    // to `replyTo`'s mailbox, so the callback runs on the reply thread at its
    // next pump. onError receives the final status and reason.
    void then_on(ThreadName replyTo, SuccessCallback onSuccess, FailureCallback onError = {}) {
        if (!state_) {
            if (onError) onError(RequestStatus::Failed, "request handle is empty");
            return;
        }

        // Copy for the "reply thread is gone" path so the failure wrapper below
        // can still take ownership of the original.
        FailureCallback replyFailure = onError;

        // The continuation is only ever posted once, so one token covers both
        // the success and failure message.
        auto token = MakeSharedPtr<MessageToken>();

        if constexpr (std::is_void_v<T>) {
            state_->then(
                [replyTo, token, callback = std::move(onSuccess), onError = std::move(replyFailure)]() mutable {
                    if (!callback) return;
                    const bool posted = detail::postToThread(replyTo, [callback = std::move(callback)]() mutable {
                        callback();
                    }, token);
                    if (!posted && onError)
                        onError(RequestStatus::Failed, "reply thread has no live mailbox");
                },
                [replyTo, token, callback = std::move(onError)](RequestStatus status, const std::string& reason) mutable {
                    if (!callback) return;
                    detail::postToThread(replyTo, [callback = std::move(callback), status, reason]() mutable {
                        callback(status, reason);
                    }, token);
                });
        } else {
            state_->then(
                [replyTo, token, callback = std::move(onSuccess), onError = std::move(replyFailure)](T value) mutable {
                    if (!callback) return;
                    const bool posted = detail::postToThread(replyTo, [callback = std::move(callback), value = std::move(value)]() mutable {
                        callback(std::move(value));
                    }, token);
                    if (!posted && onError)
                        onError(RequestStatus::Failed, "reply thread has no live mailbox");
                },
                [replyTo, token, callback = std::move(onError)](RequestStatus status, const std::string& reason) mutable {
                    if (!callback) return;
                    detail::postToThread(replyTo, [callback = std::move(callback), status, reason]() mutable {
                        callback(status, reason);
                    }, token);
                });
        }

        replyTo_ = replyTo;
        replyToken_ = std::move(token);
    }

    void cancel() {
        enqueued_ = false;

        // Retract before cancelling the state: a completion racing this cancel
        // either sees a dead token or has its already-posted message removed.
        if (replyToken_) {
            detail::retractFromThread(replyTo_, replyToken_);
            replyToken_.reset();
            replyTo_ = ThreadName::Unknown;
        }

        if (!state_) return;
        state_->cancel();
        state_.reset();
    }

private:
    SharedPtr<detail::RequestState<T>> state_;
    bool enqueued_ = false;
    ThreadName replyTo_ = ThreadName::Unknown;
    SharedPtr<MessageToken> replyToken_;
};

} // namespace kc::engine
