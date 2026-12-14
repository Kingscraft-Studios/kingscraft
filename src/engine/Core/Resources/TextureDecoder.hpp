#pragma once

#include "engine/Core/Resources/BlockModel.hpp"

#include <cstddef>

namespace kc::engine {
    
    class TextureDecoder {
    public:
        // Decode encoded image bytes into tightly packed RGBA8 pixels.
        static DecodedTextureData decodeTextureData(const void* encoded, size_t byteCount);
        
        // Decode encoded Image from RawTextureData as parameter
        static DecodedTextureData decodeTextureData(const RawTextureData& texture);
    };

} // namespace kc::engine
