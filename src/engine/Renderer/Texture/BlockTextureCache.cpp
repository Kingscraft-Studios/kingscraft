#include "engine/Renderer/Texture/BlockTextureCache.hpp"

#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Resources/TextureDecoder.hpp"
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

        registry.forEach([&source](const std::string&, Block& block) {
            const auto& model = block.getModel();
            for (const auto& texData : model.getTextures()) {
                TextureLayer layer;
                layer.sourcePath = texData.sourcePath;

                if (!texData.isValid()) {
                    layer.failure = "read failed";
                    source.push_back(std::move(layer));
                    continue;
                }

                DecodedTextureData decoded = TextureDecoder::decodeTextureData(texData);
                if (!decoded.isValid() || decoded.width <= 0 || decoded.height <= 0) {
                    layer.failure = "decode failed";
                    source.push_back(std::move(layer));
                    continue;
                }

                layer.width = decoded.width;
                layer.height = decoded.height;
                layer.pixels = std::move(decoded.pixels);
                source.push_back(std::move(layer));
            }
        });

        // Patch per-block texture base offsets so the mesher can compute the
        // global layer. Layer i is now exactly the i-th slot collected above.
        {
            int globalIdx = 0;
            registry.forEach([&globalIdx](const std::string&, Block& b) {
                b.setTextureBaseOffset(globalIdx);
                globalIdx += static_cast<int>(b.getModel().getTextures().size());
            });
        }

        return source;
    }

} // namespace kc::engine
