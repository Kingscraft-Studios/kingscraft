#pragma once

#include <KCLink/Export.hpp>
#include <KCLink/Message.hpp>
#include <KCLink/RequestStatus.hpp>

#include <functional>
#include <memory>
#include <string>

namespace kc::link {

    namespace detail {
        struct RequestRegistry;
        struct RequestState;
    }

    using ResponseCallback = std::function<void(const Message&)>;

    // RAII cancellation token for an in-flight request. Destroying the handle
    // cancels the request silently; calling cancel() also fires the request's
    // error callback with RequestStatus::Cancelled. Stale responses for
    // cancelled or unknown ids are ignored by the connection.
    class RequestHandle {
    public:
        RequestHandle() noexcept = default;
        KCLINK_API ~RequestHandle();

        RequestHandle(const RequestHandle&) = delete;
        RequestHandle& operator=(const RequestHandle&) = delete;

        KCLINK_API RequestHandle(RequestHandle&& other) noexcept;
        KCLINK_API RequestHandle& operator=(RequestHandle&& other) noexcept;

        KCLINK_API RequestId id() const noexcept;
        KCLINK_API bool valid() const noexcept;

        // True while the request is still waiting for a response.
        KCLINK_API bool pending() const noexcept;

        // Lifecycle state of the request. An empty or moved-from handle reports
        // RequestStatus::Cancelled.
        KCLINK_API RequestStatus status() const noexcept;

        // Human-readable failure/cancellation reason; empty while pending and
        // after success.
        KCLINK_API std::string reason() const;

        // Cancels the request and fires its error callback (if any) with
        // RequestStatus::Cancelled. Idempotent.
        KCLINK_API void cancel() noexcept;

    private:
        friend class Connection;
        friend class RequestGroup;

        RequestHandle(std::weak_ptr<detail::RequestRegistry> registry, RequestId id,
                      std::shared_ptr<detail::RequestState> state) noexcept;

        void cancelImpl(bool notify) noexcept;

        std::weak_ptr<detail::RequestRegistry> registry;
        RequestId id_ = 0;
        std::shared_ptr<detail::RequestState> state_;
    };

} // namespace kc::link
