#pragma once

#include <vulkan/vulkan.h>

#include <memory>

#include "engine/Renderer/Vulkan/Memory/Buffer.hpp"

namespace kc::engine {

    class Device;

    // A writable staging region plus the buffer/offset needed for vkCmdCopyBuffer.
    // fallbackBuffer is non-null only when the per-frame staging arena was full.
    struct StagingUpload {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceSize offset = 0;
        void* data = nullptr;
        std::unique_ptr<Buffer> fallbackBuffer;
    };

    // Uses the staging arena when it has room; otherwise allocates a dedicated
    // host-visible staging buffer. The caller must keep fallbackBuffer alive
    // until the GPU has finished the copy (normally via GpuChunkData's fence).
    StagingUpload acquireStagingUpload(Device& device, VkDeviceSize size);

} // namespace kc::engine
