#pragma once

#include "engine/Renderer/Vulkan/Core/Device.hpp"
#include "engine/Renderer/Vulkan/Sync/Semaphore.hpp"
#include "engine/Renderer/Vulkan/Sync/Fence.hpp"
#include <vector>

#include "engine/Core/Config/Constants.hpp"

namespace kc::engine {

    class SyncObjects {
    public:
        static constexpr uint32_t MAX_FRAMES_IN_FLIGHT = kc::engine::MAX_FRAMES_IN_FLIGHT;

        SyncObjects(Device& device, uint32_t swapchainImageCount);
        ~SyncObjects();

        SyncObjects(const SyncObjects&) = delete;
        SyncObjects& operator=(const SyncObjects&) = delete;

        VkSemaphore getImageAvailable(uint32_t frameIndex) const { return imageAvailable_[frameIndex]->getHandle(); }
        VkSemaphore getRenderFinished(uint32_t imageIndex) const { return renderFinished_[imageIndex]->getHandle(); }
        VkFence getInFlight(uint32_t frameIndex) const { return inFlightFences_[frameIndex]->getHandle(); }

        uint32_t getFrameCount() const { return MAX_FRAMES_IN_FLIGHT; }

    private:
        Device& device_;
        std::vector<std::unique_ptr<Semaphore>> imageAvailable_;
        std::vector<std::unique_ptr<Semaphore>> renderFinished_;
        std::vector<std::unique_ptr<Fence>> inFlightFences_;
    };

} // namespace kc::engine
