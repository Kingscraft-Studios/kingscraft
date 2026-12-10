#include <KCLink/RequestHandle.hpp>

#include "internal/RequestRegistry.hpp"
#include "internal/RequestState.hpp"

#include <utility>

namespace kc::link {

    RequestHandle::RequestHandle(std::weak_ptr<detail::RequestRegistry> registry,
                                 RequestId id,
                                 std::shared_ptr<detail::RequestState> state) noexcept
        : registry(std::move(registry)), id_(id), state_(std::move(state)) {}

    RequestHandle::~RequestHandle() { cancelImpl(false); }

    RequestHandle::RequestHandle(RequestHandle&& other) noexcept
        : registry(std::move(other.registry)),
          id_(other.id_),
          state_(std::move(other.state_)) {
        other.id_ = 0;
    }

    RequestHandle& RequestHandle::operator=(RequestHandle&& other) noexcept {
        if (this == &other) return *this;
        cancelImpl(false);
        registry = std::move(other.registry);
        id_ = other.id_;
        state_ = std::move(other.state_);
        other.id_ = 0;
        return *this;
    }

    RequestId RequestHandle::id() const noexcept { return id_; }

    bool RequestHandle::valid() const noexcept { return id_ != 0; }

    bool RequestHandle::pending() const noexcept {
        return state_ && state_->pending();
    }

    RequestStatus RequestHandle::status() const noexcept {
        if (!state_) return RequestStatus::Cancelled;
        return state_->status();
    }

    std::string RequestHandle::reason() const {
        if (!state_) return {};
        return state_->reason();
    }

    void RequestHandle::cancel() noexcept { cancelImpl(true); }

    void RequestHandle::cancelImpl(bool notify) noexcept {
        if (id_ == 0 && !state_) return;

        // Drop the registry entry first so a racing response cannot deliver the
        // success callback, then transition the shared state.
        if (auto owner = registry.lock()) owner->cancel(id_);
        if (state_) {
            // cancel() is noexcept; never let a user error callback terminate.
            try {
                state_->cancel(notify);
            } catch (...) {
            }
        }

        registry.reset();
        state_.reset();
        id_ = 0;
    }

} // namespace kc::link
