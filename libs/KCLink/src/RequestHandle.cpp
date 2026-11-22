#include <KCLink/RequestHandle.hpp>

#include "internal/RequestRegistry.hpp"

namespace kc::link {

    RequestHandle::RequestHandle(std::weak_ptr<detail::RequestRegistry> registry,
                                 RequestId id) noexcept
        : registry(std::move(registry)), id_(id) {}

    RequestHandle::~RequestHandle() { cancel(); }

    RequestHandle::RequestHandle(RequestHandle&& other) noexcept
        : registry(std::move(other.registry)), id_(other.id_) {
        other.id_ = 0;
    }

    RequestHandle& RequestHandle::operator=(RequestHandle&& other) noexcept {
        if (this == &other) return *this;
        cancel();
        registry = std::move(other.registry);
        id_ = other.id_;
        other.id_ = 0;
        return *this;
    }

    RequestId RequestHandle::id() const noexcept { return id_; }

    bool RequestHandle::valid() const noexcept { return id_ != 0 && !registry.expired(); }

    void RequestHandle::cancel() noexcept {
        if (id_ == 0) return;
        if (auto owner = registry.lock()) owner->cancel(id_);
        id_ = 0;
    }

}
