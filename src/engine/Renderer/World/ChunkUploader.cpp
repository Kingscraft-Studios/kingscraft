#include "engine/Renderer/World/ChunkUploader.hpp"

#include <cstring>
#include <unordered_set>

#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Renderer/Vulkan/Memory/StagingUpload.hpp"
#include "engine/Core/Threading/Threads/RenderThread.hpp"

namespace kc::engine {

    void GpuChunkData::cleanup(Device& device) {
        if (uploadCmd != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device.device(), device.getCommandPool(), 1, &uploadCmd);
            uploadCmd = VK_NULL_HANDLE;
        }
        uploadFence.reset();
        stagingBuffer.reset();
        vertexBuffer.reset();
        indexBuffer.reset();
        transparentVertexBuffer.reset();
        transparentIndexBuffer.reset();
    }

    void ChunkUploader::cleanup() {
        gpuChunks.clear();
        pendingUploads_.clear();
        pendingDestruction.clear();
    }

    void ChunkUploader::cleanup(Device& device) {
        for (auto& chunk : pendingDestruction) {
            chunk.data.cleanup(device);
        }
        pendingDestruction.clear();

        for (auto& [key, set] : gpuChunks) {
            for (auto& slot : set.slots) {
                if (slot) slot->cleanup(device);
            }
        }
        gpuChunks.clear();
        pendingUploads_.clear();
    }

    bool ChunkUploader::uploadReady(const GpuChunkData* slot) {
        // A null slot has no buffers in flight. Otherwise the previous copy into
        // this slot must have completed before its buffers/staging memory can be
        // overwritten for the next upload.
        return slot == nullptr ||
               slot->uploadFence == nullptr ||
               slot->uploadFence->status() == VK_SUCCESS;
    }

    void ChunkUploader::stageUpload(GpuChunkData& slot, const ChunkUploadData& data) {
        auto& device = Runtime::get().renderThread->getDevice();

        const VkDeviceSize vertexSize = data.vertices.size() * sizeof(ChunkVertex);
        const VkDeviceSize indexSize = data.indices.size() * sizeof(uint16_t);
        const VkDeviceSize transVertexSize = data.transparentVertices.size() * sizeof(ChunkVertex);
        const VkDeviceSize transIndexSize = data.transparentIndices.size() * sizeof(uint16_t);
        const VkDeviceSize totalSize = vertexSize + indexSize + transVertexSize + transIndexSize;

        // Reuse any buffer that is already big enough. This is only reached after
        // uploadReady(slot), so no in-flight copy or draw can still read it.
        auto ensureBuffer = [&device](std::unique_ptr<Buffer>& buffer,
                                      VkDeviceSize size,
                                      VkBufferUsageFlags usage) {
            if (size == 0) {
                buffer.reset();
                return;
            }
            if (buffer && buffer->getSize() >= size) return;
            buffer = std::make_unique<Buffer>(
                device,
                size,
                usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        };

        ensureBuffer(slot.vertexBuffer, vertexSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        ensureBuffer(slot.indexBuffer, indexSize, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        ensureBuffer(slot.transparentVertexBuffer, transVertexSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        ensureBuffer(slot.transparentIndexBuffer, transIndexSize, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);

        StagingUpload staging;
        if (slot.stagingBuffer && slot.stagingBuffer->getSize() >= totalSize) {
            // Dedicated fallback staging buffers are owned by the slot, so they
            // can be reused once this slot's previous upload has completed.
            staging.buffer = slot.stagingBuffer->getHandle();
            staging.data = slot.stagingBuffer->map();
        } else {
            slot.stagingBuffer.reset();
            staging = acquireStagingUpload(device, totalSize);
            slot.stagingBuffer = std::move(staging.fallbackBuffer);
        }

        VkDeviceSize offset = 0;
        if (vertexSize > 0) {
            std::memcpy(static_cast<char*>(staging.data) + offset, data.vertices.data(), vertexSize);
            offset += vertexSize;
        }
        if (indexSize > 0) {
            std::memcpy(static_cast<char*>(staging.data) + offset, data.indices.data(), indexSize);
            offset += indexSize;
        }
        if (transVertexSize > 0) {
            std::memcpy(static_cast<char*>(staging.data) + offset, data.transparentVertices.data(), transVertexSize);
            offset += transVertexSize;
        }
        if (transIndexSize > 0) {
            std::memcpy(static_cast<char*>(staging.data) + offset, data.transparentIndices.data(), transIndexSize);
            offset += transIndexSize;
        }

        // The previous command buffer has completed (uploadReady), so free it
        // before recording the replacement copy.
        if (slot.uploadCmd != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device.device(), device.getCommandPool(), 1, &slot.uploadCmd);
            slot.uploadCmd = VK_NULL_HANDLE;
        }
        slot.uploadFence.reset();
        slot.uploadFence = std::make_unique<Fence>(device);

        VkCommandBuffer cmd = device.beginSingleTimeCommands();
        slot.uploadCmd = cmd;

        offset = 0;
        if (vertexSize > 0) {
            VkBufferCopy copy{};
            copy.srcOffset = staging.offset + offset;
            copy.size = vertexSize;
            vkCmdCopyBuffer(cmd, staging.buffer, slot.vertexBuffer->getHandle(), 1, &copy);
            offset += vertexSize;
        }
        if (indexSize > 0) {
            VkBufferCopy copy{};
            copy.srcOffset = staging.offset + offset;
            copy.size = indexSize;
            vkCmdCopyBuffer(cmd, staging.buffer, slot.indexBuffer->getHandle(), 1, &copy);
            offset += indexSize;
        }
        if (transVertexSize > 0) {
            VkBufferCopy copy{};
            copy.srcOffset = staging.offset + offset;
            copy.size = transVertexSize;
            vkCmdCopyBuffer(cmd, staging.buffer, slot.transparentVertexBuffer->getHandle(), 1, &copy);
            offset += transVertexSize;
        }
        if (transIndexSize > 0) {
            VkBufferCopy copy{};
            copy.srcOffset = staging.offset + offset;
            copy.size = transIndexSize;
            vkCmdCopyBuffer(cmd, staging.buffer, slot.transparentIndexBuffer->getHandle(), 1, &copy);
            offset += transIndexSize;
        }

        device.submitAsync(cmd, slot.uploadFence->getHandle());

        slot.indexCount = static_cast<uint32_t>(data.indices.size());
        slot.transparentIndexCount = static_cast<uint32_t>(data.transparentIndices.size());
    }

    bool ChunkUploader::tryApplyPending(uint64_t chunkKey) {
        auto pendingIt = pendingUploads_.find(chunkKey);
        if (pendingIt == pendingUploads_.end()) return false;

        auto setIt = gpuChunks.find(chunkKey);
        if (setIt == gpuChunks.end()) {
            if (pendingIt->second.unload) {
                pendingUploads_.erase(pendingIt);
                return true;
            }

            ChunkSlots set;
            set.slots[0] = std::make_unique<GpuChunkData>();
            stageUpload(*set.slots[0], pendingIt->second.data);
            set.activeSlot = 0;
            gpuChunks.emplace(chunkKey, std::move(set));
            pendingUploads_.erase(pendingIt);
            return true;
        }

        ChunkSlots& set = setIt->second;
        if (pendingIt->second.unload) {
            for (auto& slot : set.slots) {
                if (slot)
                    pendingDestruction.push_back({chunkKey, std::move(*slot), frameCount_ + CLEANUP_DELAY});
            }
            gpuChunks.erase(setIt);
            pendingUploads_.erase(pendingIt);
            return true;
        }

        const size_t target = 1u - set.activeSlot;
        if (!uploadReady(set.slots[target].get())) return false;

        if (!set.slots[target])
            set.slots[target] = std::make_unique<GpuChunkData>();

        stageUpload(*set.slots[target], pendingIt->second.data);
        set.activeSlot = target;
        pendingUploads_.erase(pendingIt);
        return true;
    }

    void ChunkUploader::upload(ChunkUploadData data) {
        const uint64_t chunkKey = data.chunkKey;
        const bool empty = data.vertices.empty() && data.indices.empty() &&
                           data.transparentVertices.empty() && data.transparentIndices.empty();

        PendingUpload pending;
        pending.unload = empty;
        pending.data = std::move(data);
        pendingUploads_[chunkKey] = std::move(pending);
        tryApplyPending(chunkKey);
    }

    void ChunkUploader::unload(uint64_t chunkKey) {
        PendingUpload pending;
        pending.unload = true;
        pending.data.chunkKey = chunkKey;
        pendingUploads_[chunkKey] = std::move(pending);
        tryApplyPending(chunkKey);
    }

    bool ChunkUploader::destroyIfReady(DeferredGpuChunk& chunk) {
        if (frameCount_ < chunk.destroyAfterFrame)
            return false;

        if (!uploadReady(&chunk.data))
            return false;

        auto& device = Runtime::get().renderThread->getDevice();
        chunk.data.cleanup(device);
        return true;
    }

    void ChunkUploader::collectDestroyedChunks(const std::vector<TerrainDraw>& draws) {
        (void)draws;

        std::erase_if(pendingDestruction, [this](DeferredGpuChunk& chunk) {
            return destroyIfReady(chunk);
        });

        // A pending edit may have been held back because the target slot was
        // still in flight. Recheck once per frame; the fence is polled here
        // instead of during drawing.
        std::vector<uint64_t> keys;
        keys.reserve(pendingUploads_.size());
        for (const auto& [key, pending] : pendingUploads_) {
            (void)pending;
            keys.push_back(key);
        }
        for (uint64_t key : keys)
            tryApplyPending(key);

        ++frameCount_;
    }

}
