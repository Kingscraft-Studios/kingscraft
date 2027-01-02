#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

#include "engine/Util/WeakPtr.hpp"

namespace kc::engine {

    class UiTextureRegistry {
    public:
        using ReleaseFn = std::function<void(uint32_t)>;

        explicit UiTextureRegistry(ReleaseFn release)
            : release_(std::move(release)) {}

        void release(uint32_t slot) const {
            if (release_) release_(slot);
        }

    private:
        ReleaseFn release_;
    };

    // RAII handle to one UI-owned texture slot (directly uploaded RGBA data).
    class UiTextureHandle {
    public:
        static constexpr uint32_t INVALID_SLOT = 0xFFFFFFFFu;

        UiTextureHandle() = default;
        ~UiTextureHandle() { reset(); }

        UiTextureHandle(UiTextureHandle&& other) noexcept
            : registry_(std::move(other.registry_)), slot_(other.slot_) {
            other.slot_ = INVALID_SLOT;
        }

        UiTextureHandle& operator=(UiTextureHandle&& other) noexcept {
            if (this != &other) {
                reset();
                registry_ = std::move(other.registry_);
                slot_ = other.slot_;
                other.slot_ = INVALID_SLOT;
            }
            return *this;
        }

        UiTextureHandle(const UiTextureHandle&) = delete;
        UiTextureHandle& operator=(const UiTextureHandle&) = delete;

        void reset() {
            if (slot_ == INVALID_SLOT) return;
            if (auto registry = registry_.lock()) registry->release(slot_);
            slot_ = INVALID_SLOT;
            registry_.reset();
        }

        uint32_t index() const { return slot_; }
        bool valid() const { return slot_ != INVALID_SLOT; }
        explicit operator bool() const { return valid(); }

    private:
        friend class UiWrapper;

        UiTextureHandle(WeakPtr<UiTextureRegistry> registry, uint32_t slot)
            : registry_(std::move(registry)), slot_(slot) {}

        WeakPtr<UiTextureRegistry> registry_;
        uint32_t slot_ = INVALID_SLOT;
    };

} // namespace kc::engine
