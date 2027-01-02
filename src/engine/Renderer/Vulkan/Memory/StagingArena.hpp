#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>
#include <memory>
#include <optional>

#include "engine/Util/Ptr.hpp"

namespace kc::engine {

    class Device;
    class Buffer;

    struct StagingAllocation {
        VkBuffer buffer;
        VkDeviceSize offset;
        void* data;
    };

    class StagingArena {
    public:
        static constexpr int SLOT_COUNT = 4;
        // 28-byte vertices made each chunk upload ~1.75x larger than before.
        // This is only a fast path; uploads that do not fit fall back to a
        // dedicated staging buffer, so a fixed size can never overflow again.
        static constexpr VkDeviceSize SLOT_SIZE = 32 * 1024 * 1024;

        StagingArena(Device& device, VkDeviceSize slotSize = SLOT_SIZE);
        ~StagingArena();

        // Returns std::nullopt when the current frame's slot cannot fit the
        // request (or the request is larger than a whole slot). Callers must
        // handle that case; no out-of-bounds pointer is ever returned.
        std::optional<StagingAllocation> tryAlloc(VkDeviceSize size);

        void advanceFrame();

    private:
        Device& device_;
        VkDeviceSize slotSize_;
        Ptr<Buffer> buffer_;
        void* mapped_ = nullptr;
        VkDeviceSize slotOffset_[SLOT_COUNT] = {};
        uint64_t frameIndex_ = 0;
    };

} // namespace kc::engine
