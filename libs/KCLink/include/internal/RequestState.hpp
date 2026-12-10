#pragma once

#ifndef KCLINK_INTERNAL_COMPILATION
#error "KCLink internal header: not part of the public API"
#endif

#include <KCLink/RequestStatus.hpp>

#include <mutex>
#include <string>
#include <utility>

namespace kc::link::detail {

    // Shared result slot for one in-flight request. The handle reads status and
    // the registry transitions it exactly once. Keeping the error callback here
    // (rather than in the registry entry) lets an explicit handle cancellation
    // notify even after the entry has been erased.
    struct RequestState {
        explicit RequestState(ErrorCallback onError) : onError_(std::move(onError)) {}

        RequestStatus status() const noexcept {
            std::lock_guard lock(mutex_);
            return status_;
        }

        std::string reason() const {
            std::lock_guard lock(mutex_);
            return reason_;
        }

        bool pending() const noexcept {
            std::lock_guard lock(mutex_);
            return status_ == RequestStatus::Pending;
        }

        // Marks the request succeeded and drops the error callback. Returns
        // false when the request already terminated (e.g. it was cancelled
        // while the response was being delivered), in which case the success
        // callback must not run.
        bool complete() noexcept {
            std::lock_guard lock(mutex_);
            if (status_ != RequestStatus::Pending) return false;
            status_ = RequestStatus::Succeeded;
            onError_ = nullptr;
            return true;
        }

        // Marks the request Failed and fires onError, outside the lock.
        void fail(std::string reason) {
            ErrorCallback callback;
            {
                std::lock_guard lock(mutex_);
                if (status_ != RequestStatus::Pending) return;
                status_ = RequestStatus::Failed;
                reason_ = std::move(reason);
                callback = std::move(onError_);
                onError_ = nullptr;
            }
            if (callback) callback(RequestStatus::Failed, reason_);
        }

        // Marks the request Cancelled. When notify is true the error callback
        // runs; the destructor path cancels silently.
        void cancel(bool notify) {
            ErrorCallback callback;
            std::string reason;
            {
                std::lock_guard lock(mutex_);
                if (status_ != RequestStatus::Pending) return;
                status_ = RequestStatus::Cancelled;
                reason_ = "request cancelled";
                reason = reason_;
                if (notify) callback = std::move(onError_);
                onError_ = nullptr;
            }
            if (callback) callback(RequestStatus::Cancelled, reason);
        }

    private:
        mutable std::mutex mutex_;
        RequestStatus status_ = RequestStatus::Pending;
        std::string reason_;
        ErrorCallback onError_;
    };

} // namespace kc::link::detail
