#pragma once

#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/Core/Registry/RegistryKey.hpp"
#include "../Resources/ResourceKey.hpp"

namespace kc::engine {

template<typename T>
class Registry {
    struct Entry {
        std::shared_ptr<T> entry;
    };

    std::unordered_map<std::string, Entry> entries_;
    mutable std::shared_mutex entriesMutex_;
    Registry() = default;
public:
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

    static Registry<T>& getRegistry() {
        static Registry<T> instance;
        return instance;
    }

    // Builds a stable handle from an identifier. Does not register the entry
    // itself; the static RegistryKey pattern relies on that (keys exist before
    // the block objects are loaded). add() performs the actual registration.
    RegistryKey<T> createKey(const ResourceKey& location) {
        return RegistryKey<T>(location.identifier);
    }

    void add(const RegistryKey<T>& key, std::unique_ptr<T> entry) {
        add(key.identifier_, std::move(entry));
    }
    void add(const ResourceKey& location, std::unique_ptr<T> entry) {
        add(location.identifier, std::move(entry));
    }

    bool remove(const RegistryKey<T>& key) { return remove(key.identifier_); }
    bool remove(const ResourceKey& location) { return remove(location.identifier); }
    bool remove(const std::string& identifier);



    T* get(const std::string& identifier) const {
        std::shared_lock<std::shared_mutex> lock(entriesMutex_);
        auto it = entries_.find(identifier);
        return (it != entries_.end()) ? it->second.entry.get() : nullptr;
    }
    T* get(const ResourceKey& location) const { return get(location.identifier); }

    // Strong-ref lookup: callers that retain the object across an await or a
    // concurrent reload hold it alive instead of a potentially dangling raw
    // pointer. Prefer this over get() on worker threads.
    std::shared_ptr<T> getShared(const std::string& identifier) const {
        std::shared_lock<std::shared_mutex> lock(entriesMutex_);
        auto it = entries_.find(identifier);
        return (it != entries_.end()) ? it->second.entry : nullptr;
    }

    size_t size() const {
        std::shared_lock<std::shared_mutex> lock(entriesMutex_);
        return entries_.size();
    }

    template<typename Fn>
    void forEach(Fn&& fn) const {
        std::shared_lock<std::shared_mutex> lock(entriesMutex_);
        for (const auto& [identifier, e] : entries_)
            if (e.entry) fn(identifier, *e.entry);
    }

private:
    void add(const std::string& identifier, std::unique_ptr<T> entry) {
        std::unique_lock<std::shared_mutex> lock(entriesMutex_);
        entries_[identifier] = Entry{std::shared_ptr<T>(std::move(entry))};
    }
};

template<typename T>
bool Registry<T>::remove(const std::string& identifier) {
    std::unique_lock<std::shared_mutex> lock(entriesMutex_);
    return entries_.erase(identifier) > 0;
}


template<typename T>
T* RegistryKey<T>::operator->() const {
    return Registry<T>::getRegistry().get(identifier_);
}

template<typename T>
RegistryKey<T>::operator T*() const {
    return Registry<T>::getRegistry().get(identifier_);
}

template<typename T>
RegistryKey<T>::operator T&() const {
    return *Registry<T>::getRegistry().get(identifier_);
}

} // namespace kc::engine