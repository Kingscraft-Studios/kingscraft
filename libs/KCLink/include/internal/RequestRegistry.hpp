#pragma once

#ifndef KCLINK_INTERNAL_COMPILATION
#error "KCLink internal header: not part of the public API"
#endif

#include "internal/RequestState.hpp"

#include <KCLink/Message.hpp>
#include <KCLink/RequestHandle.hpp>

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace kc::link::detail {

    // Owns the callbacks waiting for responses on one Connection. Shared with
    // RequestHandle via weak_ptr, so a stale handle can never call into a
    // destroyed connection.
    struct RequestRegistry {
        RequestRegistry() = default;
        ~RequestRegistry();

        RequestRegistry(const RequestRegistry&) = delete;
        RequestRegistry& operator=(const RequestRegistry&) = delete;

        RequestId allocate() noexcept;
        void add(RequestId id, ResponseCallback callback,
                 std::shared_ptr<RequestState> state);
        void cancel(RequestId id) noexcept;
        bool deliver(RequestId id, const Message& response);

        // Drops every pending request without notifying. Used by local
        // abort()/disconnect() and by the destructor.
        void clear() noexcept;

        // Fails every pending request and fires its error callback. Used when
        // the event loop observes that the peer is gone.
        void failAll(std::string reason);

    private:
        struct PendingRequest {
            ResponseCallback onSuccess;
            std::shared_ptr<RequestState> state;
        };

        std::mutex mutex;
        std::unordered_map<RequestId, PendingRequest> pending;
        RequestId next = 1;
    };

} // namespace kc::link::detail
