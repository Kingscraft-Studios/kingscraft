#pragma once

#include <KCLink/Export.hpp>
#include <KCLink/Message.hpp>

#include <functional>
#include <memory>

namespace kc::link {

    namespace detail {
        struct RequestRegistry;
    }

    using ResponseCallback = std::function<void(const Message&)>;

    // RAII cancellation token for an in-flight request. Destroying the handle
    // (or calling cancel) prevents the response callback from running. Stale
    // responses for cancelled or unknown ids are ignored by the connection.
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
        KCLINK_API void cancel() noexcept;

    private:
        friend class Connection;

        RequestHandle(std::weak_ptr<detail::RequestRegistry> registry, RequestId id) noexcept;

        std::weak_ptr<detail::RequestRegistry> registry;
        RequestId id_ = 0;
    };

}
