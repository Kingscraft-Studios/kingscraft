#pragma once

#include <stdexcept>
#include <string>

namespace kc::engine {

// Thrown by RequestHandle::get()/get_for() when the work failed, was cancelled,
// or the caller already registered a continuation.
class RequestError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

enum class RequestStatus {
    Pending,
    Succeeded,
    Failed,
    Cancelled
};

} // namespace kc::engine
