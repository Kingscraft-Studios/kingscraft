#pragma once

#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/World/Chunk/BlockGrid.hpp"
#include "engine/Core/World/Chunk/Chunk.hpp"
#include <glm/glm.hpp>
#include <algorithm>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace kc::engine {

    // Face direction metadata
    // dir: 0=PosY, 1=NegY, 2=PosZ, 3=NegZ, 4=PosX, 5=NegX
    constexpr int kNormAxis[6] = {1, 1, 2, 2, 0, 0};
    constexpr int kNormSign[6] = {1, -1, 1, -1, 1, -1};
    constexpr int kUAxis[6] = {0, 0, 0, 0, 2, 2};
    constexpr int kVAxis[6] = {2, 2, 1, 1, 1, 1};

    constexpr int kNx[6] = { 0,  0,  0,  0,  1, -1};
    constexpr int kNy[6] = { 1, -1,  0,  0,  0,  0};
    constexpr int kNz[6] = { 0,  0,  1, -1,  0,  0};

    constexpr FaceDir kFaceDirs[6] = {
        FaceDir::PosY, FaceDir::NegY,
        FaceDir::PosZ, FaceDir::NegZ,
        FaceDir::PosX, FaceDir::NegX
    };

    constexpr glm::vec3 kAxisVec[3] = {
        glm::vec3(1, 0, 0),
        glm::vec3(0, 1, 0),
        glm::vec3(0, 0, 1)
    };

    // Winding for full-cube greedy quads built from (base, du, dv) with the
    // axis conventions above. true => reverse the default triangle order.
    constexpr bool kReverseWinding[6] = {
        false,  // PosY
        true,   // NegY
        true,   // PosZ
        false,  // NegZ
        false,  // PosX
        true    // NegX
    };

    class BlockInfoTable {
    public:
        void build() {
            transparent_.clear();
            fullCube_.clear();
            blocksById_.clear();
            Registry<Block>::getRegistry().forEach([this](uint64_t encodedId, const Block& block) {
                blocksById_.emplace(encodedId, &block);
                transparent_.emplace(&block, block.isTransparent());
                fullCube_.emplace(&block, block.getModel().isFullCube());
            });
        }
        const Block* getBlock(uint64_t encodedId) const {
            if (encodedId == 0) return nullptr;
            auto it = blocksById_.find(encodedId);
            return it != blocksById_.end() ? it->second : nullptr;
        }
        bool isTransparent(const Block* block) const {
            if (!block) return false;
            auto it = transparent_.find(block);
            return it != transparent_.end() && it->second;
        }
        bool isFullCube(const Block* block) const {
            if (!block) return false;
            auto it = fullCube_.find(block);
            return it != fullCube_.end() && it->second;
        }
    private:
        std::unordered_map<uint64_t, const Block*> blocksById_;
        std::unordered_map<const Block*, bool> transparent_;
        std::unordered_map<const Block*, bool> fullCube_;
    };

    struct MeshContext {
        const BlockGrid& blockGrid;
        int N = 0;
        int height = 0;
        int yBase = 0;
        int yEnd = 0;
        const std::vector<const Block*>* edgePosX = nullptr;
        const std::vector<const Block*>* edgeNegX = nullptr;
        const std::vector<const Block*>* edgePosZ = nullptr;
        const std::vector<const Block*>* edgeNegZ = nullptr;
        BlockInfoTable info;

        MeshContext(const BlockGrid& grid, int n, int h, int yBase_,
                    const std::vector<const Block*>* ePosX,
                    const std::vector<const Block*>* eNegX,
                    const std::vector<const Block*>* ePosZ,
                    const std::vector<const Block*>* eNegZ)
            : blockGrid(grid), N(n), height(h), yBase(yBase_),
              edgePosX(ePosX), edgeNegX(eNegX), edgePosZ(ePosZ), edgeNegZ(eNegZ)
        {
            yEnd = std::min(yBase + static_cast<int>(SUBCHUNK_H), height);
            info.build();
        }

        bool valid() const { return yBase < height; }

        uint64_t getEncodedId(int x, int y, int z) const {
            if (y < 0 || y >= height) return 0;
            if (x < 0) {
                if (!edgeNegX || z < 0 || z >= N) return 0;
                const Block* block = (*edgeNegX)[static_cast<size_t>(y) * N + z];
                return block ? block->getEncodedId() : 0;
            }
            if (x >= N) {
                if (!edgePosX || z < 0 || z >= N) return 0;
                const Block* block = (*edgePosX)[static_cast<size_t>(y) * N + z];
                return block ? block->getEncodedId() : 0;
            }
            if (z < 0) {
                if (!edgeNegZ) return 0;
                const Block* block = (*edgeNegZ)[static_cast<size_t>(y) * N + x];
                return block ? block->getEncodedId() : 0;
            }
            if (z >= N) {
                if (!edgePosZ) return 0;
                const Block* block = (*edgePosZ)[static_cast<size_t>(y) * N + x];
                return block ? block->getEncodedId() : 0;
            }
            return blockGrid.getEncodedId(Location(x, y, z));
        }

        const Block* getBlockByEncodedId(uint64_t encodedId) const {
            return info.getBlock(encodedId);
        }

        const Block* getBlock(int x, int y, int z) const {
            return getBlockByEncodedId(getEncodedId(x, y, z));
        }
    };

    struct FaceRect {
        int u0 = 0, v0 = 0, u1 = 0, v1 = 0; // in 0..16 block-face units
        bool valid() const { return u1 > u0 && v1 > v0; }
        int area() const { return valid() ? (u1 - u0) * (v1 - v0) : 0; }
    };

} // namespace kc::engine
