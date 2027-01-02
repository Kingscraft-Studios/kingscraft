#include "engine/Core/World/Chunk/BlockGrid.hpp"

#include "engine/Core/Blocks/Block.hpp"
#include "engine/Util/SharedPtr.hpp"

#include <algorithm>

namespace kc::engine {

    BlockGrid::BlockGrid(int chunkSize, int height)
        : chunkSize(chunkSize), height(height) {
        if (chunkSize > 0 && height > 0) {
            dense_.assign(static_cast<size_t>(chunkSize) * static_cast<size_t>(height) * static_cast<size_t>(chunkSize), nullptr);
        } else {
            dense_.clear();
        }
    }

    bool BlockGrid::inBounds(const Location& loc) const {
        if (chunkSize <= 0 || height <= 0) return false;
        return loc.x >= 0 && loc.x < chunkSize && loc.y >= 0 && loc.y < height && loc.z >= 0 && loc.z < chunkSize;
    }

    const Block* BlockGrid::get(const Location& loc) const {
        if (!inBounds(loc)) return nullptr;
        const size_t idx = static_cast<size_t>(loc.y) * static_cast<size_t>(chunkSize) * static_cast<size_t>(chunkSize) +
                           static_cast<size_t>(loc.z) * static_cast<size_t>(chunkSize) +
                           static_cast<size_t>(loc.x);
        if (idx >= dense_.size()) return nullptr;
        return dense_[idx];
    }

    void BlockGrid::set(const Location& loc, const Block& block) {
        if (!inBounds(loc)) return;
        const size_t idx = static_cast<size_t>(loc.y) * static_cast<size_t>(chunkSize) * static_cast<size_t>(chunkSize) +
                           static_cast<size_t>(loc.z) * static_cast<size_t>(chunkSize) +
                           static_cast<size_t>(loc.x);
        if (idx >= dense_.size()) return;
        dense_[idx] = block.isAir() ? nullptr : &block;
    }

    size_t BlockGrid::getVolume() const {
        if (chunkSize <= 0 || height <= 0) return 0;
        return static_cast<size_t>(chunkSize) * static_cast<size_t>(height) * static_cast<size_t>(chunkSize);
    }

    SharedPtr<BlockGrid> BlockGrid::clone() const {
        auto cloned = MakeSharedPtr<BlockGrid>();
        cloned->chunkSize = chunkSize;
        cloned->height = height;
        cloned->dense_ = dense_;
        cloned->biomeIdentifiers_ = biomeIdentifiers_;
        return cloned;
    }

    SharedPtr<BlockGrid> BlockGrid::fromVector(const std::vector<const Block*>& data, int chunkSize, int height,
                                                     const std::vector<std::string>& biomeIdentifiers) {
        auto grid = MakeSharedPtr<BlockGrid>();
        grid->chunkSize = chunkSize;
        grid->height = height;
        grid->biomeIdentifiers_ = biomeIdentifiers;
        const size_t expected = (chunkSize > 0 && height > 0) ? (static_cast<size_t>(chunkSize) * static_cast<size_t>(height) * static_cast<size_t>(chunkSize)) : 0;
        if (expected == 0) {
            grid->dense_.clear();
            return grid;
        }
        if (data.size() == expected) {
            grid->dense_ = data;
        } else if (data.size() < expected) {
            grid->dense_ = data;
            grid->dense_.resize(expected, nullptr);
        } else {
            grid->dense_.assign(data.begin(), data.begin() + expected);
        }
        for (const Block*& block : grid->dense_) {
            if (block && block->isAir()) block = nullptr;
        }
        return grid;
    }

    std::vector<const Block*> BlockGrid::toVector() const {
        return dense_;
    }

    void BlockGrid::fillAir() {
        if (!dense_.empty()) {
            std::fill(dense_.begin(), dense_.end(), nullptr);
        } else if (chunkSize > 0 && height > 0) {
            dense_.assign(static_cast<size_t>(chunkSize) * static_cast<size_t>(height) * static_cast<size_t>(chunkSize), nullptr);
        }
    }

} // namespace kc::engine
