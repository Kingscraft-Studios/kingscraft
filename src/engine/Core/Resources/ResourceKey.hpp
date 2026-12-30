#pragma once

#include "engine/Util/StringUtils.hpp"

#include <string>

namespace kc::engine {
// Stable resource identity used by registries and persistent data.
class ResourceKey {
public:
    std::string identifier;

    ResourceKey() = default;
    ResourceKey(std::string ns, std::string path)
        : identifier(StringUtils::build("{}:{}", ns, path)) {}

    static ResourceKey of(const std::string& ns, const std::string& path) {
        return ResourceKey(ns, path);
    }

    static ResourceKey withDefaultNamespace(const std::string& path) {
        return ResourceKey("kingscraft", path);
    }

    const std::string& getIdentifier() const { return identifier; }

    bool operator==(const ResourceKey& o) const { return identifier == o.identifier; }
    bool operator!=(const ResourceKey& o) const { return identifier != o.identifier; }
};

} // namespace kc::engine
