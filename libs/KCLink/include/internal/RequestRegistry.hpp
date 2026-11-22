#pragma once

#ifndef KCLINK_INTERNAL_COMPILATION
#error "KCLink internal header: not part of the public API"
#endif

#include <KCLink/Message.hpp>
#include <KCLink/RequestHandle.hpp>

#include <mutex>
#include <unordered_map>

namespace kc::link::detail {

    // Owns the callbacks waiting for responses on one Connection. Shared with
    // RequestHandle via weak_ptr, so a stale handle can never call into a
    // destroyed connection.
    struct RequestRegistry {
        RequestId allocate() noexcept;
        void add(RequestId id, ResponseCallback callback);
        void cancel(RequestId id) noexcept;
        bool deliver(RequestId id, const Message& response);
        void clear() noexcept;

    private:
        std::mutex mutex;
        std::unordered_map<RequestId, ResponseCallback> pending;
        RequestId next = 1;
    };

}
