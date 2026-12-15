#pragma once

#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/World/Chunk/BlockGrid.hpp"
#include "engine/Core/World/Chunk/Chunk.hpp"
#include <glm/glm.hpp>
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
            Registry<Block>::getRegistry().forEach([this](uint64_t encoded, const Block& block) {
                transparent_.emplace(encoded, block.isTransparent());
                fullCube_.emplace(encoded, block.getModel().isFullCube());
            });
        }
        bool isTransparent(uint64_t encoded) const {
            auto it = transparent_.find(encoded);
            return it != transparent_.end() && it->second;
        }
        bool isFullCube(uint64_t encoded) const {
            auto it = fullCube_.find(encoded);
            return it != fullCube_.end() && it->second;
        }
    private:
        std::unordered_map<uint64_t, bool> transparent_;
        std::unordered_map<uint64_t, bool> fullCube_;
    };

    struct MeshContext {
        const BlockGrid& blockGrid;
        const std::vector<uint64_t>& dense;
        int N = 0;
        int height = 0;
        int yBase = 0;
        int yEnd = 0;
        const std::vector<uint64_t>* edgePosX = nullptr;
        const std::vector<uint64_t>* edgeNegX = nullptr;
        const std::vector<uint64_t>* edgePosZ = nullptr;
        const std::vector<uint64_t>* edgeNegZ = nullptr;
        Registry<Block>& registry;
        BlockInfoTable info;

        MeshContext(const BlockGrid& grid, int n, int h, int yBase_,
                    const std::vector<uint64_t>* ePosX,
                    const std::vector<uint64_t>* eNegX,
                    const std::vector<uint64_t>* ePosZ,
                    const std::vector<uint64_t>* eNegZ)
            : blockGrid(grid), dense(grid.getDenseData()), N(n), height(h), yBase(yBase_),
              edgePosX(ePosX), edgeNegX(eNegX), edgePosZ(ePosZ), edgeNegZ(eNegZ),
              registry(Registry<Block>::getRegistry())
        {
            yEnd = std::min(yBase + static_cast<int>(SUBCHUNK_H), height);
            info.build();
        }

        bool valid() const { return yBase < height; }

        uint64_t getBlock(int x, int y, int z) const {
            if (y < 0 || y >= height) return 0;
            if (x < 0) {
                if (edgeNegX) return (*edgeNegX)[static_cast<size_t>(y) * N + z];
                return 0;
            }
            if (x >= N) {
                if (edgePosX) return (*edgePosX)[static_cast<size_t>(y) * N + z];
                return 0;
            }
            if (z < 0) {
                if (edgeNegZ) return (*edgeNegZ)[static_cast<size_t>(y) * N + x];
                return 0;
            }
            if (z >= N) {
                if (edgePosZ) return (*edgePosZ)[static_cast<size_t>(y) * N + x];
                return 0;
            }
            if (!dense.empty()) {
                return dense[static_cast<size_t>(y) * N * N + z * N + x];
            }
            return blockGrid.get(Location(x, y, z));
        }
    };

    struct FaceRect {
        int u0 = 0, v0 = 0, u1 = 0, v1 = 0; // in 0..16 block-face units
        bool valid() const { return u1 > u0 && v1 > v0; }
        int area() const { return valid() ? (u1 - u0) * (v1 - v0) : 0; }
    };

} // namespace kc::engine
