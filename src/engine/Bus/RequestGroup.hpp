#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

#include "engine/Bus/RequestHandle.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

// RAII owner for a set of requests of different result types. Handles are
// moved in and stay at a stable address, so add() can return a typed reference
// the caller keeps using for get_for()/then_on() later.
class RequestGroup {
public:
    RequestGroup() = default;
    ~RequestGroup();

    RequestGroup(RequestGroup&&) noexcept = default;
    RequestGroup& operator=(RequestGroup&&) noexcept = default;
    RequestGroup(const RequestGroup&) = delete;
    RequestGroup& operator=(const RequestGroup&) = delete;

    template<typename T>
    RequestHandle<T>& add(RequestHandle<T>&& handle) {
        auto owned = MakeSharedPtr<RequestHandle<T>>(std::move(handle));
        RequestHandle<T>* view = owned.get();

        Entry entry;
        entry.cancel = [view] { view->cancel(); };
        entry.wait = [view] { return view->wait(); };
        entry.waitFor = [view](std::chrono::milliseconds timeout) { return view->wait_for(timeout); };
        entry.ready = [view] { return view->isReady(); };

        entries_.push_back(std::move(entry));
        owned_.push_back(std::move(owned));
        return *view;
    }

    void cancelAll();
    bool waitAll();

    template<typename Rep, typename Period>
    bool waitAllFor(const std::chrono::duration<Rep, Period>& timeout) {
        const auto budget = std::chrono::duration_cast<std::chrono::milliseconds>(timeout);
        bool ok = true;
        for (auto& entry : entries_) {
            if (entry.waitFor) ok = entry.waitFor(budget) && ok;
        }
        return ok;
    }

    bool allReady() const;
    std::size_t size() const;
    bool empty() const;

private:
    struct Entry {
        std::function<void()> cancel;
        std::function<bool()> wait;
        std::function<bool(std::chrono::milliseconds)> waitFor;
        std::function<bool()> ready;
    };

    std::vector<Entry> entries_;
    // Owns the typed handles; `void` erases only storage, not the handle type.
    std::vector<SharedPtr<void>> owned_;
};

} // namespace kc::engine
