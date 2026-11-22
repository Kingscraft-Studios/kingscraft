#include "internal/RequestRegistry.hpp"

#include <utility>

namespace kc::link::detail {

    RequestId RequestRegistry::allocate() noexcept {
        std::lock_guard lock(mutex);
        const RequestId id = next++;
        if (next == 0) next = 1;
        return id;
    }

    void RequestRegistry::add(RequestId id, ResponseCallback callback) {
        std::lock_guard lock(mutex);
        pending[id] = std::move(callback);
    }

    void RequestRegistry::cancel(RequestId id) noexcept {
        std::lock_guard lock(mutex);
        pending.erase(id);
    }

    bool RequestRegistry::deliver(RequestId id, const Message& response) {
        ResponseCallback callback;
        {
            std::lock_guard lock(mutex);
            const auto found = pending.find(id);
            if (found == pending.end()) return false;
            callback = std::move(found->second);
            pending.erase(found);
        }

        if (callback) callback(response);
        return true;
    }

    void RequestRegistry::clear() noexcept {
        std::lock_guard lock(mutex);
        pending.clear();
    }

}
