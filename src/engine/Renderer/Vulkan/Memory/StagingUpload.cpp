#include "engine/Renderer/Vulkan/Memory/StagingUpload.hpp"

#include <string>

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Util/LogUtils.hpp"

namespace kc::engine {

    StagingUpload acquireStagingUpload(Device& device, VkDeviceSize size) {
        StagingUpload result;

        if (size == 0) return result;

        if (auto arenaStaging = device.getStagingArena().tryAlloc(size)) {
            result.buffer = arenaStaging->buffer;
            result.offset = arenaStaging->offset;
            result.data = arenaStaging->data;
            return result;
        }

        // The arena is a fixed fast path. A busy frame can exhaust it, so fall
        // back to an exact-sized staging buffer instead of ever writing past
        // the arena's mapped memory.
        auto fallback = std::make_unique<Buffer>(
            device,
            size,
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        result.data = fallback->map();
        result.buffer = fallback->getHandle();
        result.offset = 0;
        result.fallbackBuffer = std::move(fallback);

        static uint64_t fallbackCount = 0;
        if (++fallbackCount == 1 || fallbackCount % 64 == 0) {
            LogUtils::warn(
                ThreadName::Renderer,
                "StagingUpload",
                "Staging arena full; using dedicated staging buffer (" +
                    std::to_string(size) + " bytes, occurrence " +
                    std::to_string(fallbackCount) + ")");
        }

        return result;
    }

} // namespace kc::engine
