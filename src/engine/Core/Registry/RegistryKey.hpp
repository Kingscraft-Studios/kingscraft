#pragma once

#include <string>
#include <utility>

namespace kc::engine {

template<typename T> class Registry;

template<typename T>
class RegistryKey {
    std::string identifier_;
    friend class Registry<T>;
public:
    RegistryKey() = default;
    explicit RegistryKey(std::string identifier)
        : identifier_(std::move(identifier)) {}

    const std::string& getIdentifier() const { return identifier_; }

    explicit operator bool() const { return !identifier_.empty(); }

    T* operator->() const;
    operator T*() const;
    operator T&() const;

    bool operator==(const RegistryKey& o) const { return identifier_ == o.identifier_; }
    bool operator!=(const RegistryKey& o) const { return identifier_ != o.identifier_; }
    bool operator<(const RegistryKey& o) const { return identifier_ < o.identifier_; }
};

} // namespace kc::engine