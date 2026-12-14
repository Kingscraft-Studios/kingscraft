#define STB_IMAGE_IMPLEMENTATION
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_truetype.h>

#include "engine/Core/Resources/Stb.hpp"

#include <limits>
#include <utility>

namespace kc::engine {

    struct Stb::FontInfo::Impl {
        stbtt_fontinfo native{};
    };

    Stb::FontInfo::FontInfo() : impl_(std::make_unique<Impl>()) {}
    Stb::FontInfo::~FontInfo() = default;
    Stb::FontInfo::FontInfo(FontInfo&&) noexcept = default;
    Stb::FontInfo& Stb::FontInfo::operator=(FontInfo&&) noexcept = default;

    unsigned char* Stb::loadImageFromMemory(const void* encoded, size_t byteCount, int* width, int* height, int* sourceChannels, int desiredChannels) {
        if (!encoded || byteCount == 0 || byteCount > static_cast<size_t>(std::numeric_limits<int>::max())) {
            return nullptr;
        }
        return stbi_load_from_memory(static_cast<const stbi_uc*>(encoded), static_cast<int>(byteCount), width, height, sourceChannels, desiredChannels);
    }

    void Stb::freeImage(void* pixels) {
        stbi_image_free(pixels);
    }

    bool Stb::getImageInfoFromMemory(const void* encoded, size_t byteCount, int* width, int* height, int* sourceChannels) {
        if (!encoded || byteCount == 0 || byteCount > static_cast<size_t>(std::numeric_limits<int>::max())) {
            return false;
        }
        return stbi_info_from_memory(static_cast<const stbi_uc*>(encoded), static_cast<int>(byteCount), width, height, sourceChannels) != 0;
    }

    bool Stb::initializeFont(FontInfo& font, const unsigned char* data, int offset) {
        if (!font.impl_ || !data) return false;
        return stbtt_InitFont(&font.impl_->native, data, offset) != 0;
    }

    float Stb::scaleForPixelHeight(const FontInfo& font, float pixelHeight) {
        if (!font.impl_) return 0.0f;
        return stbtt_ScaleForPixelHeight(&font.impl_->native, pixelHeight);
    }

    int Stb::findGlyphIndex(const FontInfo& font, int codepoint) {
        if (!font.impl_) return 0;
        return stbtt_FindGlyphIndex(&font.impl_->native, codepoint);
    }

    void Stb::getGlyphMetrics(const FontInfo& font, int glyphIndex, int* advanceWidth, int* leftSideBearing) {
        if (!font.impl_) return;
        stbtt_GetGlyphHMetrics(&font.impl_->native, glyphIndex, advanceWidth, leftSideBearing);
    }

    void Stb::getGlyphBitmapBox(const FontInfo& font, int glyphIndex, float scaleX, float scaleY, int* x0, int* y0, int* x1, int* y1) {
        if (!font.impl_) return;
        stbtt_GetGlyphBitmapBox(&font.impl_->native, glyphIndex, scaleX, scaleY, x0, y0, x1, y1);
    }

    void Stb::makeGlyphBitmap(const FontInfo& font, unsigned char* output, int width, int height, int stride, float scaleX, float scaleY, int glyphIndex) {
        if (!font.impl_ || !output) return;
        stbtt_MakeGlyphBitmap(&font.impl_->native, output, width, height, stride, scaleX, scaleY, glyphIndex);
    }

} // namespace kc::engine
