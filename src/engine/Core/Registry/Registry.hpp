#pragma once

#include <memory>
#include <mutex>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

#include "engine/Core/Registry/RegistryKey.hpp"
#include "engine/Core/Resources/ResourceKey.hpp"
#include "engine/Util/Ptr.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

class ChunkSerializer;

template<typename T>
class Registry {
    std::unordered_map<std::string, std::unique_ptr<RegistryEntry<T>>> entries_;
    mutable std::shared_mutex entriesMutex_;
    Registry() = default;
public:
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

    static Registry& getRegistry() {
        static Registry instance;
        return instance;
    }

    // Builds a stable handle slot from an identifier without registering an
    // object; static keys exist before the block objects are loaded.
    RegistryKey<T> createKey(const ResourceKey& location) {
        if (location.identifier.empty())
            throw std::invalid_argument("Registry keys require a non-empty resource identifier");

        std::unique_lock lock(entriesMutex_);
        auto& entry = entries_[location.identifier];
        if (!entry) entry = std::unique_ptr<RegistryEntry<T>>(new RegistryEntry<T>(location));
        return RegistryKey<T>(entry.get());
    }

    void add(const RegistryKey<T>& key, Ptr<T> entry) {
        if (!key.entry_)
            throw std::invalid_argument("Cannot register an object with an empty registry key");
        if (!entry)
            throw std::invalid_argument("Cannot register a null object");

        std::unique_lock lock(entriesMutex_);
        const auto it = entries_.find(key.entry_->location_.identifier);
        if (it == entries_.end() || it->second.get() != key.entry_)
            throw std::invalid_argument("Registry key does not belong to this registry");

        key.entry_->object_.store(SharedPtr<T>(std::move(entry)), std::memory_order_release);
    }
    void add(const ResourceKey& location, Ptr<T> entry) {
        if (location.identifier.empty())
            throw std::invalid_argument("Registry entries require a non-empty resource identifier");
        if (!entry)
            throw std::invalid_argument("Cannot register a null object");

        std::unique_lock lock(entriesMutex_);
        auto& registryEntry = entries_[location.identifier];
        if (!registryEntry)
            registryEntry = std::unique_ptr<RegistryEntry<T>>(new RegistryEntry<T>(location));
        registryEntry->object_.store(SharedPtr<T>(std::move(entry)), std::memory_order_release);
    }

    size_t size() const {
        std::shared_lock lock(entriesMutex_);
        size_t count = 0;
        for (const auto& [identifier, entry] : entries_)
            if (entry->object_.load(std::memory_order_acquire)) ++count;
        return count;
    }

    template<typename Fn>
    void forEach(Fn&& fn) const {
        std::shared_lock lock(entriesMutex_);
        for (const auto& [identifier, entry] : entries_) {
            auto object = entry->object_.load(std::memory_order_acquire);
            if (object) fn(identifier, *object);
        }
    }

private:
    friend class ChunkSerializer;

    T* getObject(const std::string& identifier) const {
        std::shared_lock lock(entriesMutex_);
        const auto it = entries_.find(identifier);
        return it != entries_.end()
            ? it->second->object_.load(std::memory_order_acquire).get()
            : nullptr;
    }
};

} // namespace kc::engine