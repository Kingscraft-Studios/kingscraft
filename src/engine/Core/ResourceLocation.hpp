#pragma once

#include "engine/Util/Hash.hpp"
#include "engine/Util/StringUtils.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace kc::engine {

namespace ResourceLocations {
    constexpr std::string_view DEFAULT_NAMESPACE = "kingscraft";
}

// Carries both the raw string identifier and its fast encoded (hashed) form.
// The encoding is one-way, so the registry keeps the raw string alongside the
// encoded key to be able to decode saved data back into a readable identifier.
class ResourceLocation {
public:
    std::string identifier;
    uint64_t encoded = 0;

    ResourceLocation() = default;
    ResourceLocation(std::string ns, std::string path)
        : identifier(StringUtils::build("{}:{}", ns, path)) {
        encoded = fnv1a64(identifier);
    }

    static ResourceLocation of(const std::string& ns, const std::string& path) {
        return ResourceLocation(ns, path);
    }

    static ResourceLocation withDefaultNamespace(const std::string& path) {
        return ResourceLocation(std::string(ResourceLocations::DEFAULT_NAMESPACE), path);
    }

    const std::string& getIdentifier() const { return identifier; }
    uint64_t getEncoded() const { return encoded; }

    bool operator==(const ResourceLocation& o) const { return identifier == o.identifier; }
    bool operator!=(const ResourceLocation& o) const { return identifier != o.identifier; }
};

} // namespace kc::engine
