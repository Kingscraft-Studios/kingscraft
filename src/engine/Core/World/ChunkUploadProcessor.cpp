#include "engine/Core/World/ChunkUploadProcessor.hpp"

#include <cstring>
#include <unordered_set>

#include "engine/Core/Runtime.hpp"
#include "engine/Threads/RenderThread.hpp"
#include "engine/Util/LogUtils.hpp"

namespace kc::engine {

    void GpuChunkData::cleanup(Device& device) {
        if (uploadCmd != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device.device(), device.getCommandPool(), 1, &uploadCmd);
            uploadCmd = VK_NULL_HANDLE;
        }
        uploadFence.reset();
        vertexBuffer.reset();
        indexBuffer.reset();
        transparentVertexBuffer.reset();
        transparentIndexBuffer.reset();
    }

    void ChunkUploadProcessor::cleanup() {
        gpuChunks.clear();
        pendingDestruction.clear();
    }

    void ChunkUploadProcessor::cleanup(Device& device) {
        for (auto& chunk : pendingDestruction) {
            chunk.data.cleanup(device);
        }
        pendingDestruction.clear();
        for (auto& [key, chunk] : gpuChunks) {
            chunk.cleanup(device);
        }
        gpuChunks.clear();
    }

    void ChunkUploadProcessor::upload(const ChunkUploadData &data) {
        auto& device = Runtime::get().renderThread->getDevice();

        auto it = gpuChunks.find(data.chunkKey);
        if (it != gpuChunks.end()) {
            pendingDestruction.push_back({data.chunkKey, std::move(it->second), frameCount_ + CLEANUP_DELAY});
            gpuChunks.erase(it);
        }

        if (data.vertices.empty() && data.indices.empty() &&
            data.transparentVertices.empty() && data.transparentIndices.empty())
            return;

        GpuChunkData gpuChunk{};

        VkDeviceSize vertexSize = data.vertices.size() * sizeof(ChunkVertex);
        VkDeviceSize indexSize = data.indices.size() * sizeof(uint16_t);
        VkDeviceSize transVertexSize = data.transparentVertices.size() * sizeof(ChunkVertex);
        VkDeviceSize transIndexSize = data.transparentIndices.size() * sizeof(uint16_t);

        if (vertexSize > 0) {
            gpuChunk.vertexBuffer = std::make_unique<Buffer>(
                device,
                vertexSize,
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
            );
        }

        if (indexSize > 0) {
            gpuChunk.indexBuffer = std::make_unique<Buffer>(
                device,
                indexSize,
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
            );
        }

        if (transVertexSize > 0) {
            gpuChunk.transparentVertexBuffer = std::make_unique<Buffer>(
                device,
                transVertexSize,
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
            );
        }

        if (transIndexSize > 0) {
            gpuChunk.transparentIndexBuffer = std::make_unique<Buffer>(
                device,
                transIndexSize,
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
            );
        }

        VkDeviceSize totalSize = vertexSize + indexSize + transVertexSize + transIndexSize;
        StagingAllocation staging = device.getStagingArena().alloc(totalSize);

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

        VkFenceCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        gpuChunk.uploadFence = std::make_unique<Fence>(device, info.flags);

        VkCommandBuffer cmd = device.beginSingleTimeCommands();
        gpuChunk.uploadCmd = cmd;
        offset = 0;
        if (vertexSize > 0) {
            VkBufferCopy copy{};
            copy.srcOffset = staging.offset + offset;
            copy.size = vertexSize;
            vkCmdCopyBuffer(cmd, staging.buffer, gpuChunk.vertexBuffer->getHandle(), 1, &copy);
            offset += vertexSize;
        }
        if (indexSize > 0) {
            VkBufferCopy copy{};
            copy.srcOffset = staging.offset + offset;
            copy.size = indexSize;
            vkCmdCopyBuffer(cmd, staging.buffer, gpuChunk.indexBuffer->getHandle(), 1, &copy);
            offset += indexSize;
        }
        if (transVertexSize > 0) {
            VkBufferCopy copy{};
            copy.srcOffset = staging.offset + offset;
            copy.size = transVertexSize;
            vkCmdCopyBuffer(cmd, staging.buffer, gpuChunk.transparentVertexBuffer->getHandle(), 1, &copy);
            offset += transVertexSize;
        }
        if (transIndexSize > 0) {
            VkBufferCopy copy{};
            copy.srcOffset = staging.offset + offset;
            copy.size = transIndexSize;
            vkCmdCopyBuffer(cmd, staging.buffer, gpuChunk.transparentIndexBuffer->getHandle(), 1, &copy);
            offset += transIndexSize;
        }

        device.submitAsync(cmd, gpuChunk.uploadFence->getHandle());

        gpuChunk.indexCount = static_cast<uint32_t>(data.indices.size());
        gpuChunk.transparentIndexCount = static_cast<uint32_t>(data.transparentIndices.size());

        gpuChunks[data.chunkKey] = std::move(gpuChunk);
    }

    void ChunkUploadProcessor::unload(uint64_t chunkKey) {
        auto it = gpuChunks.find(chunkKey);
        if (it == gpuChunks.end()) return;

        pendingDestruction.push_back({chunkKey, std::move(it->second), frameCount_ + CLEANUP_DELAY});
        gpuChunks.erase(it);
    }

    bool ChunkUploadProcessor::destroyIfReady(DeferredGpuChunk& chunk) {
        if (frameCount_ < chunk.destroyAfterFrame)
            return false;

        auto& device = Runtime::get().renderThread->getDevice();

        if (chunk.data.uploadFence && chunk.data.uploadFence->status() != VK_SUCCESS)
            return false;

        chunk.data.cleanup(device);
        return true;
    }

    void ChunkUploadProcessor::collectDestroyedChunks(const std::vector<TerrainDraw>& draws) {
        std::erase_if(pendingDestruction, [this](DeferredGpuChunk& chunk) {
            return destroyIfReady(chunk);
        });
        ++frameCount_;
    }
}
