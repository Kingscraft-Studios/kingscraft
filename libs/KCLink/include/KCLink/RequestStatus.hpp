#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace kc::link {

    // Lifecycle of a request registered with Connection::sendRequest.
    //
    //   Pending   -- waiting for a response
    //   Succeeded -- response delivered; the success callback ran
    //   Failed    -- the connection dropped or lost the peer
    //   Cancelled -- the handle was cancelled (explicitly or by destruction)
    //
    // A default-constructed / moved-from handle reports Cancelled because it no
    // longer owns a request.
    enum class RequestStatus : std::uint8_t {
        Pending,
        Succeeded,
        Failed,
        Cancelled
    };

    // Invoked when a request ends without a response. `status` is Failed or
    // Cancelled; `reason` is a short human-readable description.
    //
    // Cancelling a handle (RequestHandle::cancel, RequestGroup::cancelAll) and
    // losing the peer both invoke this callback. Locally calling
    // Connection::abort() / Connection::disconnect() does not: it only marks
    // pending requests as Cancelled, because the caller initiated teardown.
    using ErrorCallback = std::function<void(RequestStatus status, const std::string& reason)>;

    inline const char* requestStatusName(RequestStatus status) noexcept {
        switch (status) {
            case RequestStatus::Pending: return "Pending";
            case RequestStatus::Succeeded: return "Succeeded";
            case RequestStatus::Failed: return "Failed";
            case RequestStatus::Cancelled: return "Cancelled";
        }
        return "Unknown";
    }

} // namespace kc::link
