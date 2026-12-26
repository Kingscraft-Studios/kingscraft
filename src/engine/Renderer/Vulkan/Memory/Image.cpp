#include "engine/Renderer/Vulkan/Memory/Image.hpp"

namespace kc::engine {

    Image::Image(Device& device, const VkImageCreateInfo& info, VkMemoryPropertyFlags properties)
        : device_(device) {
        auto result = device_.getAllocator().createImage(info, properties);
        image_ = result.image;
        allocation_ = result.allocation;
    }

    Image::~Image() {
        reset();
    }

    Image::Image(Image&& other) noexcept
        : device_(other.device_), image_(other.image_), allocation_(other.allocation_) {
        other.image_ = VK_NULL_HANDLE;
        other.allocation_ = nullptr;
    }

    Image& Image::operator=(Image&& other) noexcept {
        if (this != &other) {
            reset();
            image_ = other.image_;
            allocation_ = other.allocation_;
            other.image_ = VK_NULL_HANDLE;
            other.allocation_ = nullptr;
        }
        return *this;
    }

    void Image::reset() {
        if (image_ != VK_NULL_HANDLE || allocation_ != nullptr) {
            device_.getAllocator().destroyImage(image_, allocation_);
        }
        image_ = VK_NULL_HANDLE;
        allocation_ = nullptr;
    }

} // namespace kc::engine
