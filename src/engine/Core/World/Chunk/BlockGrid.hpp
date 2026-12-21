#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include "engine/Core/World/Chunk/Location.hpp"

namespace kc::engine {

    class Block;

    // Hybrid BlockGrid: dense array in memory for O(1) access + cache locality.
    // Air (0) is the default and should NEVER be treated as a "special sparse entry".
    // Serialization format remains unchanged in Phase 1.

    class BlockGrid {
    public:
        BlockGrid() = default;
        BlockGrid(int chunkSize, int height);

        BlockGrid(const BlockGrid&) = default;
        BlockGrid(BlockGrid&&) = default;
        BlockGrid& operator=(const BlockGrid&) = default;
        BlockGrid& operator=(BlockGrid&&) = default;

        // Map Like API. Encoded ids are an internal storage detail: reads
        // return the registered Block, and writes accept a Block directly.
        const Block* get(const Location& loc) const;
        // Fast raw-cell access for meshing and other ID-oriented paths.
        uint64_t getEncodedId(const Location& loc) const;
        void set(const Location& loc, const Block& block);
        bool inBounds(const Location& loc) const;

        // Dimensions
        int getChunkSize() const { return chunkSize; }
        int getHeight() const { return height; }
        size_t getVolume() const;

        // COW
        std::shared_ptr<BlockGrid> clone() const;

        // Migration helpers (only for Phase 1 boundaries)
        static std::shared_ptr<BlockGrid> fromVector(const std::vector<uint64_t>& data, int chunkSize, int height);
        std::vector<uint64_t> toVector() const;

        void fillAir();

    private:
        int chunkSize = 0;
        int height = 0;

        // Row-major: index = y * chunkSize * chunkSize + z * chunkSize + x
        std::vector<uint64_t> dense_;
    };

    using BlockGridPtr = std::shared_ptr<BlockGrid>;
    using ConstBlockGridPtr = std::shared_ptr<const BlockGrid>;
}
