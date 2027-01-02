#pragma once
#include <memory>

#include "engine/Renderer/Vulkan/Memory/Buffer.hpp"
#include "engine/Renderer/Vulkan/Sync/Fence.hpp"
#include "engine/Util/Ptr.hpp"

namespace kc::engine {
    struct GpuChunkData {
        Ptr<Buffer> vertexBuffer;
        Ptr<Buffer> indexBuffer;
        uint32_t indexCount = 0;

        // Transparent stream (water/glass): drawn after the opaque pass with
        // blending enabled and depth writes off.
        Ptr<Buffer> transparentVertexBuffer;
        Ptr<Buffer> transparentIndexBuffer;
        uint32_t transparentIndexCount = 0;

        Ptr<Fence> uploadFence;
        VkCommandBuffer uploadCmd = VK_NULL_HANDLE;

        // Only set when the upload could not use the staging arena. Kept alive
        // until the upload fence signals so the GPU never reads freed memory.
        Ptr<Buffer> stagingBuffer;

        void cleanup(Device& device);
    };
}
