#pragma once
#include <memory>

#include "engine/Renderer/Vulkan/Memory/Buffer.hpp"
#include "engine/Renderer/Vulkan/Sync/Fence.hpp"

namespace kc::engine {
    struct GpuChunkData {
        std::unique_ptr<Buffer> vertexBuffer;
        std::unique_ptr<Buffer> indexBuffer;
        uint32_t indexCount = 0;

        // Transparent stream (water/glass): drawn after the opaque pass with
        // blending enabled and depth writes off.
        std::unique_ptr<Buffer> transparentVertexBuffer;
        std::unique_ptr<Buffer> transparentIndexBuffer;
        uint32_t transparentIndexCount = 0;

        std::unique_ptr<Fence> uploadFence;
        VkCommandBuffer uploadCmd = VK_NULL_HANDLE;

        // Only set when the upload could not use the staging arena. Kept alive
        // until the upload fence signals so the GPU never reads freed memory.
        std::unique_ptr<Buffer> stagingBuffer;

        void cleanup(Device& device);
    };
}
