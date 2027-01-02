#pragma once

#include <cstddef>
#include <memory>

#include "engine/Util/Ptr.hpp"

namespace kc::engine {

    // The engine's single gateway to the stb libraries used by the project.
    // Keep third-party stb headers and calls inside Stb.cpp.
    class Stb {
    public:
        class FontInfo {
        public:
            FontInfo();
            ~FontInfo();
            FontInfo(FontInfo&&) noexcept;
            FontInfo& operator=(FontInfo&&) noexcept;

            FontInfo(const FontInfo&) = delete;
            FontInfo& operator=(const FontInfo&) = delete;

        private:
            struct Impl;
            Ptr<Impl> impl_;
            friend class Stb;
        };

        static unsigned char* loadImageFromMemory(
            const void* encoded, size_t byteCount, int* width, int* height,
            int* sourceChannels, int desiredChannels);
        static void freeImage(void* pixels);
        static bool getImageInfoFromMemory(
            const void* encoded, size_t byteCount, int* width, int* height,
            int* sourceChannels);

        static bool initializeFont(FontInfo& font, const unsigned char* data, int offset);
        static float scaleForPixelHeight(const FontInfo& font, float pixelHeight);
        static int findGlyphIndex(const FontInfo& font, int codepoint);
        static void getGlyphMetrics(
            const FontInfo& font, int glyphIndex, int* advanceWidth, int* leftSideBearing);
        static void getGlyphBitmapBox(
            const FontInfo& font, int glyphIndex, float scaleX, float scaleY,
            int* x0, int* y0, int* x1, int* y1);
        static void makeGlyphBitmap(
            const FontInfo& font, unsigned char* output, int width, int height,
            int stride, float scaleX, float scaleY, int glyphIndex);
    };

} // namespace kc::engine
