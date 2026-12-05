#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace kc::engine {

    // FNV-1a 64-bit. The offset basis/prime are kept exactly as the project has
    // always used them so existing hashes (registry keys, chunk mesh hashes)
    // stay stable across this refactor.
    inline constexpr std::uint64_t FNV1A64_OFFSET = 1469598103934665603ull;
    inline constexpr std::uint64_t FNV1A64_PRIME = 1099511628211ull;

    // Byte-range form used for content hashing (e.g. Chunk::hashBytes).
    inline std::uint64_t fnv1a64(const std::uint8_t* data, std::size_t size) {
        std::uint64_t hash = FNV1A64_OFFSET;
        for (std::size_t i = 0; i < size; ++i) {
            hash ^= static_cast<std::uint64_t>(data[i]);
            hash *= FNV1A64_PRIME;
        }
        return hash;
    }

    // String form used by ResourceLocation; constexpr so identifiers can be
    // hashed at compile time when needed.
    constexpr std::uint64_t fnv1a64(std::string_view str) {
        std::uint64_t hash = FNV1A64_OFFSET;
        for (char c : str) {
            hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(c));
            hash *= FNV1A64_PRIME;
        }
        return hash;
    }

} // namespace kc::engine
