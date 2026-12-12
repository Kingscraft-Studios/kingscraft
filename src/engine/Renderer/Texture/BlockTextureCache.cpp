#include "engine/Renderer/Texture/BlockTextureCache.hpp"

#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include <stb_image.h>
#include <string>
#include <utility>
#include <vector>

namespace kc::engine {

    std::vector<TextureLayer> BlockTextureCache::collectLayers() {
        auto& registry = Registry<Block>::getRegistry();

        // Decode one layer per declared texture slot, in registry order.
        // Failures keep their slot (instead of being skipped) so the layer
        // indices the mesher computes stay valid and never shift onto a
        // neighbour's texture.
        std::vector<TextureLayer> source;

        registry.forEach([&source](uint64_t, Block& block) {
            const auto& model = block.getModel();
            for (const auto& texData : model.getTextures()) {
                TextureLayer layer;
                layer.sourcePath = texData.sourcePath;

                if (!texData.isValid()) {
                    layer.failure = "read failed";
                    source.push_back(std::move(layer));
                    continue;
                }

                int w = 0, h = 0, channels = 0;
                unsigned char* pixels = stbi_load_from_memory(
                    reinterpret_cast<const stbi_uc*>(texData.rawData.data()),
                    static_cast<int>(texData.rawData.size()),
                    &w, &h, &channels, STBI_rgb_alpha);
                if (!pixels || w <= 0 || h <= 0) {
                    if (pixels) stbi_image_free(pixels);
                    layer.failure = "decode failed";
                    source.push_back(std::move(layer));
                    continue;
                }

                layer.width = w;
                layer.height = h;
                layer.pixels.assign(pixels, pixels + static_cast<size_t>(w) * h * 4);
                stbi_image_free(pixels);
                source.push_back(std::move(layer));
            }
        });

        // Patch per-block texture base offsets so the mesher can compute the
        // global layer. Layer i is now exactly the i-th slot collected above.
        {
            int globalIdx = 0;
            registry.forEach([&globalIdx](uint64_t, Block& b) {
                b.setTextureBaseOffset(globalIdx);
                globalIdx += static_cast<int>(b.getModel().getTextures().size());
            });
        }

        return source;
    }

} // namespace kc::engine
