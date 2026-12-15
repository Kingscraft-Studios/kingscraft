#pragma once

#include <array>
#include <cstddef>
#include <deque>
#include <memory>
#include <unordered_map>
#include <vector>

#include "engine/Core/World/Chunk/ChunkUploadData.hpp"
#include "engine/Renderer/World/GpuChunkData.hpp"
#include "engine/Renderer/Frame/FrameScene.hpp"

namespace kc::engine {
    class ChunkUploader {
    public:
        ~ChunkUploader() {
            gpuChunks.clear();
            pendingUploads_.clear();
            pendingDestruction.clear();
        }

        void upload(ChunkUploadData data);
        void unload(uint64_t chunkKey);
        void collectDestroyedChunks(const std::vector<TerrainDraw>& draws);

        void cleanup();
        void cleanup(Device& device);

        // Return the slot that is currently safe to draw. Uploads are staged into
        // the *other* slot and only become active once their copy has been queued,
        // so a remesh never leaves a chunk without valid buffers.
        const GpuChunkData* getChunkData(uint64_t chunkKey) const {
            auto it = gpuChunks.find(chunkKey);
            if (it == gpuChunks.end()) return nullptr;
            const ChunkSlots& set = it->second;
            return set.slots[set.activeSlot].get();
        }

    private:
        static constexpr uint64_t CLEANUP_DELAY = 4;
        static constexpr size_t SLOT_COUNT = 2;

        struct ChunkSlots {
            std::array<std::unique_ptr<GpuChunkData>, SLOT_COUNT> slots{};
            size_t activeSlot = 0;
        };

        // One pending request per chunk key: a later edit supersedes an earlier
        // one. A null data pointer means "unload".
        struct PendingUpload {
            ChunkUploadData data;
            bool unload = false;
        };

        struct DeferredGpuChunk {
            uint64_t chunkKey;
            GpuChunkData data;
            uint64_t destroyAfterFrame;
        };

        static bool uploadReady(const GpuChunkData* slot);
        void stageUpload(GpuChunkData& slot, const ChunkUploadData& data);
        bool tryApplyPending(uint64_t chunkKey);
        bool destroyIfReady(DeferredGpuChunk& chunk);

        std::unordered_map<uint64_t, ChunkSlots> gpuChunks;
        std::unordered_map<uint64_t, PendingUpload> pendingUploads_;
        std::vector<DeferredGpuChunk> pendingDestruction;
        uint64_t frameCount_ = 0;
    };
}
