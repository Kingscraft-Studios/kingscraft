#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Memory/Buffer.hpp"
#include "engine/Core/World/Chunk/BlockGrid.hpp"
#include "engine/Core/World/Chunk/Location.hpp"
#include <vector>
#include <memory>
#include <array>
#include <cstdint>
#include <cstring>
#include <glm/glm.hpp>

namespace kc::engine {

    static constexpr uint32_t SUBCHUNK_H = 4;
    static constexpr int MAX_SUBCHUNKS = 128;

    // One bit per sub-chunk. A full-height column is 384 / SUBCHUNK_H = 96
    // sub-chunks, so a 32-bit mask is both too small and undefined to shift past
    // bit 31; 128 bits covers the height cap.
    static_assert(MAX_SUBCHUNKS * static_cast<int>(SUBCHUNK_H) >= 384,
                  "MAX_SUBCHUNKS must cover a full-height world");

    struct SubChunkMask {
        std::array<uint64_t, MAX_SUBCHUNKS / 64> words{};

        void set(size_t i) {
            if (i < static_cast<size_t>(MAX_SUBCHUNKS)) words[i >> 6] |= (1ull << (i & 63));
        }
        bool test(size_t i) const {
            return i < static_cast<size_t>(MAX_SUBCHUNKS) &&
                   (words[i >> 6] & (1ull << (i & 63))) != 0;
        }
        bool empty() const {
            for (uint64_t w : words) if (w) return false;
            return true;
        }
        void merge(const SubChunkMask& other) {
            for (size_t w = 0; w < words.size(); ++w) words[w] |= other.words[w];
        }
    };

    // Packed terrain vertex (12 bytes).
    // localPos is chunk-local (x/z 0..16, y 0..384) quantized to 1/16 block units.
    // UV is stored as float16 (supports tile-repeat >1 and normalized 0..1).
    // texFace packs texture layer index (bits 0-12) and FaceDir (bits 13-15) for
    // CPU-side border/gate splicing.
    struct ChunkVertex {
        uint16_t x = 0;        // pos.x * 16
        uint16_t y = 0;        // pos.y * 16
        uint16_t z = 0;        // pos.z * 16
        uint16_t texFace = 0;  // [12:0]=texIndex, [15:13]=face
        uint16_t u = 0;        // half-float UV.u
        uint16_t v = 0;        // half-float UV.v

        static constexpr uint32_t POS_SCALE = 16;
        static constexpr uint16_t TEX_INDEX_MASK = 0x1FFFu;
        static constexpr uint32_t FACE_SHIFT = 13;

        static uint16_t floatToHalf(float f) {
            uint32_t bits;
            std::memcpy(&bits, &f, sizeof(bits));
            uint32_t sign = (bits >> 16) & 0x8000u;
            uint32_t mantissa = bits & 0x7FFFFFu;
            int exp = static_cast<int>((bits >> 23) & 0xFFu) - 127 + 15;

            if (exp >= 0x1F) {
                // Inf/NaN -> clamp to finite max to avoid shader surprises.
                return static_cast<uint16_t>(sign | 0x7BFFu);
            }
            if (exp <= 0) {
                if (exp < -10) return static_cast<uint16_t>(sign);
                mantissa = (mantissa | 0x800000u) >> (1 - exp);
                return static_cast<uint16_t>(sign + ((mantissa + 0x00001000u) >> 13));
            }
            return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10) | ((mantissa + 0x00001000u) >> 13));
        }

        static uint16_t packPos(float v) {
            // Values are chunk-local and non-negative; quantize to 1/16 block.
            float scaled = v * static_cast<float>(POS_SCALE);
            int q = static_cast<int>(scaled + (scaled >= 0.0f ? 0.5f : -0.5f));
            if (q < 0) q = 0;
            if (q > 0xFFFF) q = 0xFFFF;
            return static_cast<uint16_t>(q);
        }

        static ChunkVertex make(const glm::vec3& pos, const glm::vec2& uv, uint32_t texIndex, uint32_t face = 0) {
            ChunkVertex vtx;
            vtx.x = packPos(pos.x);
            vtx.y = packPos(pos.y);
            vtx.z = packPos(pos.z);
            vtx.texFace = static_cast<uint16_t>((texIndex & TEX_INDEX_MASK) | ((face & 0x7u) << FACE_SHIFT));
            vtx.u = floatToHalf(uv.x);
            vtx.v = floatToHalf(uv.y);
            return vtx;
        }

        uint32_t texIndex() const { return static_cast<uint32_t>(texFace & TEX_INDEX_MASK); }
        uint32_t face() const { return (texFace >> FACE_SHIFT) & 0x7u; }

        static VkVertexInputBindingDescription getBindingDescription() {
            VkVertexInputBindingDescription desc{};
            desc.binding = 0;
            desc.stride = sizeof(ChunkVertex);
            desc.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
            return desc;
        }

        static std::array<VkVertexInputAttributeDescription, 2> getAttributeDescriptions() {
            std::array<VkVertexInputAttributeDescription, 2> desc{};
            // location 0: packed local position + tex/face (x,y,z,texFace) as uint16x4
            desc[0].binding = 0;
            desc[0].location = 0;
            desc[0].format = VK_FORMAT_R16G16B16A16_UINT;
            desc[0].offset = offsetof(ChunkVertex, x);
            // location 1: UV as float16x2
            desc[1].binding = 0;
            desc[1].location = 1;
            desc[1].format = VK_FORMAT_R16G16_SFLOAT;
            desc[1].offset = offsetof(ChunkVertex, u);
            return desc;
        }
    };

    static_assert(sizeof(ChunkVertex) == 12, "ChunkVertex must be 12 bytes");
    static_assert(offsetof(ChunkVertex, texFace) == 6, "texFace must follow xyz");
    static_assert(offsetof(ChunkVertex, u) == 8, "u must follow texFace");
    static_assert(offsetof(ChunkVertex, v) == 10, "v must follow u");

    struct SubChunk {
        int yBase = 0;
        std::vector<ChunkVertex> vertices;
        std::vector<uint16_t> indices;
        uint32_t indexCount = 0;
        std::vector<ChunkVertex> transparentVertices;
        std::vector<uint16_t> transparentIndices;
        uint32_t transparentIndexCount = 0;
        bool meshNeeded = true;
    };

    // Block grid storage (Phase 1: hybrid dense BlockGrid). Mesh tasks grab
    // the handle (no copy); block edits copy-on-write.
    using BlockDataPtr = BlockGridPtr;

    // Per-block classification bits resolved once per heightmap rebuild, so the
    // 384-deep column scan never touches the block registry.
    struct BlockFlags {
        bool nonAir       = false;  // anything but air
        bool motionBlocks = false;  // stops an entity walking through
        bool liquid       = false;  // carries a fluid state
        bool oceanFloor   = false;  // counts as seabed rather than ocean fill
        bool transparent  = false;
    };

    class Chunk {
    public:
        Chunk(glm::ivec2 gridPos, int verticesPerAxis, float spacing, int height);

        glm::ivec2 getGridPos() const { return gridPos_; }
        glm::vec3 getWorldOrigin() const { return worldOrigin_; }
        int getVerticesPerAxis() const { return verticesPerAxis_; }

        std::vector<SubChunk>& getSubChunks() { return subChunks_; }
        const std::vector<SubChunk>& getSubChunks() const { return subChunks_; }

        const std::vector<uint64_t>& getBlockData() const {
            static const std::vector<uint64_t> empty;
            if (blockGrid_) return blockGrid_->getDenseData();
            return empty;
        }
        BlockGridPtr getBlockDataPtr() const { return blockGrid_; }
        BlockGridPtr getBlockGrid() const { return blockGrid_; }
        void setBlockData(BlockGridPtr grid, int chunkSize, int height);
        uint64_t getBlock(const Location& loc) const;
        void setBlock(const Location& loc, uint64_t blockId);

        int getBlockDataSize() const { return chunkSize_; }
        int getHeight() const { return height_; }

        // World Y of this chunk's local Y 0. Local Y is 0-based inside the
        // chunk; only the World/player boundary converts.
        int getMinY() const { return minY_; }
        int getMaxY() const { return minY_ + height_ - 1; }
        int worldToLocalY(int worldY) const { return worldY - minY_; }
        int localToWorldY(int localY) const { return localY + minY_; }

        // Heightmaps mirror vanilla Heightmap.Types, including its storage
        // convention: a heightmap holds the "first available" Y, i.e. one
        // above the topmost matching block, so an empty column reads 0 rather
        // than colliding with a column whose lowest block is at local Y 0.
        // Predicates follow vanilla:
        //   WORLD_SURFACE   = not air
        //   OCEAN_FLOOR     = motion blocking        (water is ocean fill, not floor)
        //   MOTION_BLOCKING = motion blocking or liquid
        // Values are chunk-local; add minY_ for world space.
        uint16_t getWorldSurfaceFirstAvailable(int localX, int localZ) const {
            return worldSurfaceHeightMap_[static_cast<size_t>(localZ) * chunkSize_ + localX];
        }
        uint16_t getMotionBlockingFirstAvailable(int localX, int localZ) const {
            return motionBlockingHeightMap_[static_cast<size_t>(localZ) * chunkSize_ + localX];
        }
        uint16_t getOceanFloorFirstAvailable(int localX, int localZ) const {
            return oceanFloorHeightMap_[static_cast<size_t>(localZ) * chunkSize_ + localX];
        }

        // Same three maps as topmost *block* Y, -1 when the column is empty.
        int getWorldSurfaceTopY(int localX, int localZ) const {
            return static_cast<int>(getWorldSurfaceFirstAvailable(localX, localZ)) - 1;
        }
        int getMotionBlockingTopY(int localX, int localZ) const {
            return static_cast<int>(getMotionBlockingFirstAvailable(localX, localZ)) - 1;
        }
        int getOceanFloorTopY(int localX, int localZ) const {
            return static_cast<int>(getOceanFloorFirstAvailable(localX, localZ)) - 1;
        }

        // Vertical extremes of every non-air cell, used for frustum culling and
        // for bounding the mesh job range.
        uint16_t getMaxHeight() const { return maxHeight_; }
        uint16_t getMinHeight() const { return minHeight_; }

        // Sub-chunks worth meshing. A sub-chunk holding only air produces no
        // geometry, so it is never handed to the mesher. Occupancy bit 0 = has
        // non-air, bit 1 = has transparent (geometry may exist either way).
        bool isSubChunkOccupied(size_t subIndex) const {
            return subIndex < subOccupancy_.size() && (subOccupancy_[subIndex] & 1u) != 0;
        }
        bool isSubChunkTransparent(size_t subIndex) const {
            return subIndex < subOccupancy_.size() && (subOccupancy_[subIndex] & 2u) != 0;
        }
        // Half-open [first, last] sub-chunk index range that can contain
        // geometry. Empty chunks report an empty range.
        std::pair<size_t, size_t> occupiedSubChunkRange() const {
            if (subChunks_.empty() || !hasOccupiedSubChunks_) return {0, 0};
            return {firstOccupiedSub_, lastOccupiedSub_ + 1};
        }

        bool isRemeshNeeded() const;
        void markDirty();
        void markRemeshed();

        void upload();

    private:
        glm::ivec2 gridPos_;
        glm::vec3 worldOrigin_;
        int verticesPerAxis_;
        float spacing_;

        std::vector<SubChunk> subChunks_;

        BlockGridPtr blockGrid_;
        int chunkSize_ = 0;
        int height_ = 0;
        int minY_ = 0;

        std::vector<uint16_t> worldSurfaceHeightMap_;
        std::vector<uint16_t> motionBlockingHeightMap_;
        std::vector<uint16_t> oceanFloorHeightMap_;
        uint16_t maxHeight_ = 0;
        uint16_t minHeight_ = 0;

        std::vector<uint8_t> subOccupancy_;
        size_t firstOccupiedSub_ = 0;
        size_t lastOccupiedSub_ = 0;
        bool hasOccupiedSubChunks_ = false;

        uint64_t lastMeshHash_ = 0;
        bool hasUploaded_ = false;

        void rebuildHeightMaps();
        // Recomputes all heightmaps, occupancy and the vertical extremes of one
        // column after a block edit.
        void refreshColumn(int localX, int localZ, const BlockGrid& grid);
        void updateOccupancy(const BlockGrid& grid);

        static uint64_t hashBytes(const uint8_t* data, size_t size);
    };

} // namespace kc::engine
