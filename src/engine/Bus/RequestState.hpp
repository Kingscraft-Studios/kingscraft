#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "engine/Bus/RequestStatus.hpp"

namespace kc::engine::detail {

// The result slot shared by the handle and the queued work. It owns the
// value, the single continuation and the wait/notify state. There is no id,
// no table and no base class: the typed handle is the only owner.
template<typename T>
class RequestState final {
public:
    using SuccessCallback = std::function<void(T)>;
    using FailureCallback = std::function<void(RequestStatus, const std::string&)>;

    void complete(T value) {
        SuccessCallback success;
        std::optional<T> callbackValue;

        {
            std::lock_guard lock(mutex_);
            if (status_ != RequestStatus::Pending) return;

            value_.emplace(std::move(value));
            status_ = RequestStatus::Succeeded;

            success = std::move(success_);
            success_ = nullptr;
            failure_ = nullptr;

            if (success) {
                callbackValue.emplace(std::move(*value_));
                value_.reset();
            }
        }

        cv_.notify_all();

        if (success) success(std::move(*callbackValue));
    }

    void fail(std::string reason) {
        FailureCallback failure;
        std::string error;

        {
            std::lock_guard lock(mutex_);
            if (status_ != RequestStatus::Pending) return;

            status_ = RequestStatus::Failed;
            error_ = std::move(reason);

            failure = std::move(failure_);
            success_ = nullptr;
            failure_ = nullptr;
            error = error_;
        }

        cv_.notify_all();

        if (failure) failure(RequestStatus::Failed, error);
    }

    // Registers the single consumer. Exactly one of a continuation or a
    // blocking take()/get() is allowed; both would race over the same value.
    void then(SuccessCallback success, FailureCallback failure) {
        if (!success && !failure) return;

        std::optional<T> ready;
        FailureCallback failureNow;
        std::string error;
        RequestStatus status;

        {
            std::lock_guard lock(mutex_);
            if (consumerRegistered_)
                throw RequestError("request already has a consumer");
            consumerRegistered_ = true;

            status = status_;
            if (status == RequestStatus::Pending) {
                success_ = std::move(success);
                failure_ = std::move(failure);
                return;
            }

            error = error_;
            if (status == RequestStatus::Succeeded && value_) {
                ready.emplace(std::move(*value_));
                value_.reset();
            } else if (failure) {
                failureNow = std::move(failure);
            }
        }

        if (status == RequestStatus::Succeeded) {
            if (success && ready) success(std::move(*ready));
        } else if (failureNow) {
            failureNow(status, error);
        }
    }

    bool wait() {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [&] { return status_ != RequestStatus::Pending; });
        return status_ == RequestStatus::Succeeded;
    }

    template<typename Rep, typename Period>
    bool wait_for(const std::chrono::duration<Rep, Period>& timeout) {
        std::unique_lock lock(mutex_);
        cv_.wait_for(lock, timeout, [&] { return status_ != RequestStatus::Pending; });
        return status_ == RequestStatus::Succeeded;
    }

    T take() {
        std::lock_guard lock(mutex_);

        // Do not consume a still-pending request: a timed-out get_for() must
        // leave the handle usable for a later continuation or bounded retry.
        if (status_ == RequestStatus::Pending)
            throw RequestError("request is still pending");
        if (consumerRegistered_)
            throw RequestError("request already has a continuation");
        consumerRegistered_ = true;

        if (status_ == RequestStatus::Cancelled)
            throw RequestError("request was cancelled");
        if (status_ == RequestStatus::Failed)
            throw RequestError(error_.empty() ? "request failed" : error_);
        if (!value_)
            throw RequestError("request result is no longer available");

        T value = std::move(*value_);
        value_.reset();
        return value;
    }

    void cancel() {
        {
            std::lock_guard lock(mutex_);
            if (status_ != RequestStatus::Pending) return;
            status_ = RequestStatus::Cancelled;
            success_ = nullptr;
            failure_ = nullptr;
        }
        cv_.notify_all();
    }

    bool isReady() const {
        std::lock_guard lock(mutex_);
        return status_ != RequestStatus::Pending;
    }

    RequestStatus status() const {
        std::lock_guard lock(mutex_);
        return status_;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::optional<T> value_;
    std::string error_;
    RequestStatus status_ = RequestStatus::Pending;
    bool consumerRegistered_ = false;
    SuccessCallback success_;
    FailureCallback failure_;
};

template<>
class RequestState<void> final {
public:
    using SuccessCallback = std::function<void()>;
    using FailureCallback = std::function<void(RequestStatus, const std::string&)>;

    void complete() {
        SuccessCallback success;

        {
            std::lock_guard lock(mutex_);
            if (status_ != RequestStatus::Pending) return;

            status_ = RequestStatus::Succeeded;

            success = std::move(success_);
            success_ = nullptr;
            failure_ = nullptr;
        }

        cv_.notify_all();

        if (success) success();
    }

    void fail(std::string reason) {
        FailureCallback failure;
        std::string error;

        {
            std::lock_guard lock(mutex_);
            if (status_ != RequestStatus::Pending) return;

            status_ = RequestStatus::Failed;
            error_ = std::move(reason);

            failure = std::move(failure_);
            success_ = nullptr;
            failure_ = nullptr;
            error = error_;
        }

        cv_.notify_all();

        if (failure) failure(RequestStatus::Failed, error);
    }

    void then(SuccessCallback success, FailureCallback failure) {
        if (!success && !failure) return;

        FailureCallback failureNow;
        std::string error;
        RequestStatus status;
        bool succeeded = false;

        {
            std::lock_guard lock(mutex_);
            if (consumerRegistered_)
                throw RequestError("request already has a consumer");
            consumerRegistered_ = true;

            status = status_;
            if (status == RequestStatus::Pending) {
                success_ = std::move(success);
                failure_ = std::move(failure);
                return;
            }

            error = error_;
            succeeded = status == RequestStatus::Succeeded;
            if (!succeeded && failure) failureNow = std::move(failure);
        }

        if (succeeded) {
            if (success) success();
        } else if (failureNow) {
            failureNow(status, error);
        }
    }

    bool wait() {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [&] { return status_ != RequestStatus::Pending; });
        return status_ == RequestStatus::Succeeded;
    }

    template<typename Rep, typename Period>
    bool wait_for(const std::chrono::duration<Rep, Period>& timeout) {
        std::unique_lock lock(mutex_);
        cv_.wait_for(lock, timeout, [&] { return status_ != RequestStatus::Pending; });
        return status_ == RequestStatus::Succeeded;
    }

    void take() {
        std::lock_guard lock(mutex_);

        if (status_ == RequestStatus::Pending)
            throw RequestError("request is still pending");
        if (consumerRegistered_)
            throw RequestError("request already has a continuation");
        consumerRegistered_ = true;

        if (status_ == RequestStatus::Cancelled)
            throw RequestError("request was cancelled");
        if (status_ == RequestStatus::Failed)
            throw RequestError(error_.empty() ? "request failed" : error_);
    }

    void cancel() {
        {
            std::lock_guard lock(mutex_);
            if (status_ != RequestStatus::Pending) return;
            status_ = RequestStatus::Cancelled;
            success_ = nullptr;
            failure_ = nullptr;
        }
        cv_.notify_all();
    }

    bool isReady() const {
        std::lock_guard lock(mutex_);
        return status_ != RequestStatus::Pending;
    }

    RequestStatus status() const {
        std::lock_guard lock(mutex_);
        return status_;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::string error_;
    RequestStatus status_ = RequestStatus::Pending;
    bool consumerRegistered_ = false;
    SuccessCallback success_;
    FailureCallback failure_;
};

} // namespace kc::engine::detail
