#include "engine/Renderer/Vulkan/Memory/StagingArena.hpp"
#include "engine/Renderer/Vulkan/Memory/Buffer.hpp"
#include "engine/Renderer/Vulkan/Core/Device.hpp"

namespace kc::engine {

    static constexpr int RECYCLE_DELAY = 2;

    static VkDeviceSize align4(VkDeviceSize value) {
        return (value + 3) & ~static_cast<VkDeviceSize>(3);
    }

    StagingArena::StagingArena(Device& device, VkDeviceSize slotSize)
        : device_(device), slotSize_(align4(slotSize)) {

        // One persistent 128 MiB buffer: give it a dedicated allocation instead
        // of reserving a larger VMA block that nothing else can suballocate from.
        buffer_ = std::make_unique<Buffer>(
            device_,
            SLOT_COUNT * slotSize_,
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            true);

        // Mapped for the arena's whole lifetime; every allocation writes through
        // this pointer.
        mapped_ = buffer_->map();
    }

    StagingArena::~StagingArena() = default;

    std::optional<StagingAllocation> StagingArena::tryAlloc(VkDeviceSize size) {
        if (size == 0) return std::nullopt;

        size = align4(size);
        if (size > slotSize_) return std::nullopt;

        const int slot = static_cast<int>(frameIndex_ % SLOT_COUNT);
        const VkDeviceSize offset = slotOffset_[slot];

        if (offset > slotSize_ || size > slotSize_ - offset) return std::nullopt;

        slotOffset_[slot] = offset + size;
        return StagingAllocation{
            buffer_->getHandle(),
            static_cast<VkDeviceSize>(slot) * slotSize_ + offset,
            static_cast<char*>(mapped_) + static_cast<VkDeviceSize>(slot) * slotSize_ + offset};
    }

    void StagingArena::advanceFrame() {
        if (frameIndex_ >= RECYCLE_DELAY) {
            uint64_t recyclableSlot = (frameIndex_ - RECYCLE_DELAY) % SLOT_COUNT;
            slotOffset_[recyclableSlot] = 0;
        }
        frameIndex_++;
    }

} // namespace kc::engine
