#pragma once

#include <KCLink/Export.hpp>
#include <KCLink/RequestHandle.hpp>

#include <cstddef>
#include <deque>

namespace kc::link {

    // RAII owner for a set of requests. Handles are moved in and stay at a
    // stable address, so add() can return a reference the caller keeps using.
    // Destroying the group cancels every remaining request silently;
    // cancelAll() notifies through each request's error callback.
    class RequestGroup {
    public:
        RequestGroup() = default;
        KCLINK_API ~RequestGroup();

        RequestGroup(RequestGroup&&) noexcept = default;
        RequestGroup& operator=(RequestGroup&&) noexcept = default;
        RequestGroup(const RequestGroup&) = delete;
        RequestGroup& operator=(const RequestGroup&) = delete;

        KCLINK_API RequestHandle& add(RequestHandle&& handle);

        // Cancels every contained request, firing Cancelled error callbacks.
        KCLINK_API void cancelAll();

        // Number of owned handles, including completed ones.
        KCLINK_API std::size_t size() const noexcept;
        KCLINK_API bool empty() const noexcept;

    private:
        std::deque<RequestHandle> handles_;
    };

} // namespace kc::link
