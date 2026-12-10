#include "internal/RequestRegistry.hpp"

#include <utility>
#include <vector>

namespace kc::link::detail {

    RequestRegistry::~RequestRegistry() { clear(); }

    RequestId RequestRegistry::allocate() noexcept {
        std::lock_guard lock(mutex);
        const RequestId id = next++;
        if (next == 0) next = 1;
        return id;
    }

    void RequestRegistry::add(RequestId id, ResponseCallback callback,
                              std::shared_ptr<RequestState> state) {
        std::lock_guard lock(mutex);
        PendingRequest& entry = pending[id];
        entry.onSuccess = std::move(callback);
        entry.state = std::move(state);
    }

    void RequestRegistry::cancel(RequestId id) noexcept {
        std::lock_guard lock(mutex);
        pending.erase(id);
    }

    bool RequestRegistry::deliver(RequestId id, const Message& response) {
        PendingRequest entry;
        {
            std::lock_guard lock(mutex);
            const auto found = pending.find(id);
            if (found == pending.end()) return false;
            entry = std::move(found->second);
            pending.erase(found);
        }

        // If cancellation won the race, do not run the success callback.
        if (entry.state && !entry.state->complete()) return true;

        if (entry.onSuccess) entry.onSuccess(response);
        return true;
    }

    void RequestRegistry::clear() noexcept {
        std::vector<std::shared_ptr<RequestState>> states;
        {
            std::lock_guard lock(mutex);
            states.reserve(pending.size());
            for (auto& [id, entry] : pending)
                states.push_back(std::move(entry.state));
            pending.clear();
        }

        for (auto& state : states)
            if (state) state->cancel(false);
    }

    void RequestRegistry::failAll(std::string reason) {
        std::vector<std::shared_ptr<RequestState>> states;
        {
            std::lock_guard lock(mutex);
            states.reserve(pending.size());
            for (auto& [id, entry] : pending)
                states.push_back(std::move(entry.state));
            pending.clear();
        }

        for (auto& state : states) {
            if (!state) continue;
            // Never let a user callback break connection teardown.
            try {
                state->fail(reason);
            } catch (...) {
            }
        }
    }

} // namespace kc::link::detail
