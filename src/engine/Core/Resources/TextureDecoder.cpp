#include "engine/Core/Resources/TextureDecoder.hpp"

#include "engine/Core/Resources/Stb.hpp"

namespace kc::engine {

    DecodedTextureData TextureDecoder::decodeTextureData(const void* encoded, size_t byteCount) {
        DecodedTextureData decoded;
        int width = 0;
        int height = 0;
        int channels = 0;
        unsigned char* pixels = Stb::loadImageFromMemory(
            encoded, byteCount, &width, &height, &channels, 4);
        if (!pixels) return decoded;

        if (width > 0 && height > 0) {
            decoded.width = width;
            decoded.height = height;
            decoded.pixels.assign(pixels, pixels + static_cast<size_t>(width) * height * 4);
        }
        Stb::freeImage(pixels);
        return decoded;
    }

    DecodedTextureData TextureDecoder::decodeTextureData(const RawTextureData& texture) {
        return decodeTextureData(texture.rawData.data(), texture.rawData.size());
    }
} // namespace kc::engine
