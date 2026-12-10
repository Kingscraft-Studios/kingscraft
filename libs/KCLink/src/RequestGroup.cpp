#include <KCLink/RequestGroup.hpp>

#include <utility>

namespace kc::link {

    RequestGroup::~RequestGroup() {
        // Destruction is silent: never invoke user callbacks from a destructor.
        for (auto& handle : handles_) handle.cancelImpl(false);
    }

    RequestHandle& RequestGroup::add(RequestHandle&& handle) {
        handles_.push_back(std::move(handle));
        return handles_.back();
    }

    void RequestGroup::cancelAll() {
        for (auto& handle : handles_) handle.cancel();
    }

    std::size_t RequestGroup::size() const noexcept { return handles_.size(); }

    bool RequestGroup::empty() const noexcept { return handles_.empty(); }

} // namespace kc::link
