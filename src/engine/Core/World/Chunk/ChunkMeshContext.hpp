#pragma once

#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/World/Chunk/BlockGrid.hpp"
#include "engine/Core/World/Chunk/Chunk.hpp"
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <mutex>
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

    struct MeshBlockInfo {
        const Block* block = nullptr;
        std::array<const Quad*, 6> faceQuads{};
        std::array<uint16_t, 6> faceTextures{};
        bool transparent = false;
        bool fullCube = false;
    };

    struct MeshBlockCell {
        const MeshBlockInfo* info = nullptr;

        const Block* block() const { return info ? info->block : nullptr; }
        bool isTransparent() const { return info && info->transparent; }
        bool isFullCube() const { return info && info->fullCube; }
    };

    class BlockInfoTable {
    public:
        void build() {
            blocksById_.clear();
            Registry<Block>::getRegistry().forEach([this](uint64_t encodedId, const Block& block) {
                MeshBlockInfo blockInfo;
                blockInfo.block = &block;
                blockInfo.transparent = block.isTransparent();
                blockInfo.fullCube = block.getModel().isFullCube();
                for (int dir = 0; dir < 6; ++dir) {
                    const Quad* quad = block.getModel().findQuad(kFaceDirs[dir]);
                    blockInfo.faceQuads[dir] = quad;
                    if (quad) {
                        blockInfo.faceTextures[dir] = static_cast<uint16_t>(
                            block.getTextureBaseOffset() + quad->tileIndex);
                    }
                }
                blocksById_.emplace(encodedId, blockInfo);
            });
        }
        const MeshBlockInfo* get(uint64_t encodedId) const {
            if (encodedId == 0) return nullptr;
            auto it = blocksById_.find(encodedId);
            return it != blocksById_.end() ? &it->second : nullptr;
        }
    private:
        std::unordered_map<uint64_t, MeshBlockInfo> blocksById_;
    };

    struct MeshChunkData {
        const BlockGrid& blockGrid;
        int N = 0;
        int height = 0;
        const std::vector<const Block*>* edgePosX = nullptr;
        const std::vector<const Block*>* edgeNegX = nullptr;
        const std::vector<const Block*>* edgePosZ = nullptr;
        const std::vector<const Block*>* edgeNegZ = nullptr;
        BlockInfoTable info;
        mutable std::vector<MeshBlockCell> blockCells;
        mutable std::vector<uint8_t> decodedLayers;
        mutable std::vector<uint8_t> nonFullLayerFlags;
        mutable std::vector<uint64_t> fullCubeXRows;
        mutable std::vector<uint64_t> fullCubeZRows;
        mutable std::mutex decodeMutex;
        size_t side = 0;
        size_t layer = 0;

        MeshChunkData(const BlockGrid& grid, int n, int h,
                    const std::vector<const Block*>* ePosX,
                    const std::vector<const Block*>* eNegX,
                    const std::vector<const Block*>* ePosZ,
                    const std::vector<const Block*>* eNegZ)
            : blockGrid(grid), N(n), height(h),
              edgePosX(ePosX), edgeNegX(eNegX), edgePosZ(ePosZ), edgeNegZ(eNegZ)
        {
            info.build();
            if (N <= 0 || height <= 0) return;

            side = static_cast<size_t>(N + 2);
            layer = side * side;
            const size_t layers = static_cast<size_t>(height + 2);
            blockCells.resize(layers * layer);
            decodedLayers.resize(layers, 0);
            nonFullLayerFlags.resize(layers, 0);
            fullCubeXRows.resize(layers * side, 0);
            fullCubeZRows.resize(layers * side, 0);
        }

        bool valid() const { return N > 0 && height > 0; }

        void prepareSubChunk(int yBase, int yEnd) const {
            if (!valid() || blockCells.empty()) return;
            const int firstY = std::max(yBase - 1, -1);
            const int lastY = std::min(yEnd, height);
            std::lock_guard<std::mutex> lock(decodeMutex);
            for (int y = firstY; y <= lastY; ++y) {
                const size_t iy = static_cast<size_t>(y + 1);
                if (decodedLayers[iy]) continue;
                uint8_t layerFlags = 0;
                for (int z = -1; z <= N; ++z) {
                    const size_t iz = static_cast<size_t>(z + 1);
                    for (int x = -1; x <= N; ++x) {
                        const size_t ix = static_cast<size_t>(x + 1);
                        const MeshBlockInfo* blockInfo = info.get(getEncodedId(x, y, z));
                        blockCells[iy * layer + iz * side + ix] = {blockInfo};
                        if (!blockInfo) continue;
                        if (!blockInfo->fullCube) {
                            layerFlags |= 2;
                            if (x >= 0 && x < N && z >= 0 && z < N) layerFlags |= 1;
                        } else if (N <= 64 && x >= 0 && x < N && z >= 0 && z < N) {
                            fullCubeXRows[iy * side + iz] |= uint64_t{1} << x;
                            fullCubeZRows[iy * side + ix] |= uint64_t{1} << z;
                        }
                    }
                }
                nonFullLayerFlags[iy] = layerFlags;
                decodedLayers[iy] = 1;
            }
        }

        const MeshBlockCell& getCell(int x, int y, int z) const {
            static const MeshBlockCell empty{};
            if (x < -1 || x > N || z < -1 || z > N ||
                y < -1 || y > height || blockCells.empty()) return empty;

            const size_t iy = static_cast<size_t>(y + 1);
            const size_t iz = static_cast<size_t>(z + 1);
            const size_t ix = static_cast<size_t>(x + 1);
            return blockCells[iy * layer + iz * side + ix];
        }

        uint64_t getFullCubeXMask(int y, int z) const {
            if (N > 64 || y < 0 || y >= height || z < 0 || z >= N) return 0;
            return fullCubeXRows[static_cast<size_t>(y + 1) * side + static_cast<size_t>(z + 1)];
        }

        uint64_t getFullCubeZMask(int x, int y) const {
            if (N > 64 || x < 0 || x >= N || y < 0 || y >= height) return 0;
            return fullCubeZRows[static_cast<size_t>(y + 1) * side + static_cast<size_t>(x + 1)];
        }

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
            const MeshBlockInfo* blockInfo = info.get(encodedId);
            return blockInfo ? blockInfo->block : nullptr;
        }

    };

    struct MeshContext {
        const MeshChunkData& chunk;
        int N = 0;
        int height = 0;
        int yBase = 0;
        int yEnd = 0;
        bool hasNonFullBlock = false;
        bool hasNonFullBlockInNeighborhood = false;

        MeshContext(const MeshChunkData& chunk_, int yBase_)
            : chunk(chunk_), N(chunk_.N), height(chunk_.height), yBase(yBase_),
              yEnd(std::min(yBase_ + static_cast<int>(SUBCHUNK_H), chunk_.height))
        {
            if (!valid()) return;
            chunk.prepareSubChunk(yBase, yEnd);
            for (int y = std::max(yBase - 1, 0); y <= std::min(yEnd, height - 1); ++y) {
                const uint8_t flags = chunk.nonFullLayerFlags[static_cast<size_t>(y + 1)];
                hasNonFullBlockInNeighborhood |= (flags & 2) != 0;
                if (y >= yBase && y < yEnd)
                    hasNonFullBlock |= (flags & 1) != 0;
            }
        }

        bool valid() const { return yBase < height && chunk.valid(); }

        const MeshBlockCell& getCell(int x, int y, int z) const {
            static const MeshBlockCell empty{};
            if (x < -1 || x > N || z < -1 || z > N ||
                y < yBase - 1 || y > yEnd) return empty;
            return chunk.getCell(x, y, z);
        }

        uint64_t getFullCubeXMask(int y, int z) const {
            return chunk.getFullCubeXMask(y, z);
        }

        uint64_t getFullCubeZMask(int x, int y) const {
            return chunk.getFullCubeZMask(x, y);
        }

        uint64_t getEncodedId(int x, int y, int z) const {
            return chunk.getEncodedId(x, y, z);
        }

        const Block* getBlockByEncodedId(uint64_t encodedId) const {
            return chunk.getBlockByEncodedId(encodedId);
        }

        const Block* getBlock(int x, int y, int z) const {
            return getCell(x, y, z).block();
        }
    };

    struct FaceRect {
        int u0 = 0, v0 = 0, u1 = 0, v1 = 0; // in 0..16 block-face units
        bool valid() const { return u1 > u0 && v1 > v0; }
        int area() const { return valid() ? (u1 - u0) * (v1 - v0) : 0; }
    };

} // namespace kc::engine
