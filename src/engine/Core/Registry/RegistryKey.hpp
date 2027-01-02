#pragma once

#include <atomic>
#include <string>
#include <utility>

#include "engine/Core/Resources/ResourceKey.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

template<typename T> class Registry;
template<typename T> class RegistryKey;

template<typename T>
class RegistryEntry {
    ResourceKey location_;
    std::atomic<SharedPtr<T>> object_;

    explicit RegistryEntry(ResourceKey location)
        : location_(std::move(location)) {}

    friend class Registry<T>;
    friend class RegistryKey<T>;
};

template<typename T>
class RegistryKey {
    RegistryEntry<T>* entry_ = nullptr;
    friend class Registry<T>;

    explicit RegistryKey(RegistryEntry<T>* entry)
        : entry_(entry) {}

public:
    RegistryKey() = default;

    const std::string& getIdentifier() const {
        static const std::string empty;
        return entry_ ? entry_->location_.identifier : empty;
    }

    explicit operator bool() const { return entry_ != nullptr; }

    SharedPtr<T> getShared() const {
        return entry_ ? entry_->object_.load(std::memory_order_acquire) : nullptr;
    }

    T* get() const { return getShared().get(); }
    T* operator->() const { return get(); }
    operator T*() const { return get(); }
    operator T&() const { return *get(); }

    bool operator==(const RegistryKey& o) const { return getIdentifier() == o.getIdentifier(); }
    bool operator!=(const RegistryKey& o) const { return !(*this == o); }
    bool operator<(const RegistryKey& o) const { return getIdentifier() < o.getIdentifier(); }
};

} // namespace kc::engine