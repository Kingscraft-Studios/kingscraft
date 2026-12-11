#pragma once
#include <cstdint>

namespace kc::engine {
    constexpr uint64_t makeChunkKey(int gx, int gz) {
        return (static_cast<uint64_t>(static_cast<int64_t>(gx)) << 32) |
               (static_cast<uint64_t>(static_cast<int64_t>(gz)) & 0xFFFFFFFF);
    }

    constexpr int chunkKeyX(uint64_t key) {
        return static_cast<int>(key >> 32);
    }

    constexpr int chunkKeyZ(uint64_t key) {
        return static_cast<int>(static_cast<int32_t>(key & 0xFFFFFFFFu));
    }
} // namespace kc::engine
