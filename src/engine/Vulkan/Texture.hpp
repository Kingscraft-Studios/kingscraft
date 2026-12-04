#pragma once

#include "engine/Vulkan/Device.hpp"
#include "engine/Vulkan/Image.hpp"
#include "engine/Vulkan/ImageView.hpp"
#include "engine/Vulkan/Sampler.hpp"

#include <memory>
#include <string>
#include <vector>

namespace kc::engine {

    class Texture {
    public:
        Texture(Device &device, const std::vector<char>& fileData);

        Texture(const Texture&) = delete;
        Texture& operator=(const Texture&) = delete;

        VkImageView getImageView() const { return imageView_->getHandle(); }

        VkSampler getSampler() const { return sampler_->getHandle(); }

    private:
        void createTextureImage(const std::vector<char>& fileData);

        void createTextureImageView();

        void createTextureSampler();

        Device &device;

        std::unique_ptr<Image> image_;
        std::unique_ptr<ImageView> imageView_;
        std::unique_ptr<Sampler> sampler_;
    };

}  // namespace kc::engine
