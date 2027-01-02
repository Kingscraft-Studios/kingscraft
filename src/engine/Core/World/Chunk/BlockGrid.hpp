#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "engine/Core/World/Chunk/Location.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

    class Block;

    // Hybrid BlockGrid: dense array in memory for O(1) access + cache locality.
    // Air (nullptr) is the default and should NEVER be treated as a "special sparse entry".
    // Biome identifiers accompany each materialized chunk once per X/Z column.

    class BlockGrid {
    public:
        BlockGrid() = default;
        BlockGrid(int chunkSize, int height);

        BlockGrid(const BlockGrid&) = default;
        BlockGrid(BlockGrid&&) = default;
        BlockGrid& operator=(const BlockGrid&) = default;
        BlockGrid& operator=(BlockGrid&&) = default;

        // Map-like API: runtime cells hold registered block pointers directly.
        const Block* get(const Location& loc) const;
        void set(const Location& loc, const Block& block);
        bool inBounds(const Location& loc) const;

        // Dimensions
        int getChunkSize() const { return chunkSize; }
        int getHeight() const { return height; }
        size_t getVolume() const;

        // COW
        SharedPtr<BlockGrid> clone() const;

        // Conversion between block vectors and the materialized grid.
        static SharedPtr<BlockGrid> fromVector(const std::vector<const Block*>& data, int chunkSize, int height,
                                                     const std::vector<std::string>& biomeIdentifiers = {});
        std::vector<const Block*> toVector() const;

        const std::vector<std::string>& getBiomeIdentifiers() const { return biomeIdentifiers_; }
        void setBiomeIdentifiers(std::vector<std::string> identifiers) {
            biomeIdentifiers_ = std::move(identifiers);
        }

        void fillAir();

    private:
        int chunkSize = 0;
        int height = 0;

        // Row-major: index = y * chunkSize * chunkSize + z * chunkSize + x
        std::vector<const Block*> dense_;
        // Optional per-column biome names, indexed z * chunkSize + x.
        std::vector<std::string> biomeIdentifiers_;
    };

    using BlockGridPtr = SharedPtr<BlockGrid>;
    using ConstBlockGridPtr = SharedPtr<const BlockGrid>;
}
