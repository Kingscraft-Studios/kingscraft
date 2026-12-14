#pragma once
#include "engine/IO/Templates/IOTemplateBase.hpp"
#include "engine/Core/Resources/Stb.hpp"
#include "engine/Core/Resources/TextureDecoder.hpp"

namespace kc::engine {
    class TextureTemplate final : public IOTemplateBase {
    public:
        explicit TextureTemplate(DiskLayer& disk) : IOTemplateBase(disk) {}

        RawTextureData loadRaw(const std::string& path) {
            auto bytes = readBytes(path, MissingFile::Warn);
            RawTextureData tex;
            tex.sourcePath = path;

            if (!bytes || bytes->empty()) return tex;

            tex.rawData.assign(bytes->begin(), bytes->end());

            int w, h, ch = 0;
            if (Stb::getImageInfoFromMemory(tex.rawData.data(), tex.rawData.size(), &w, &h, &ch)) {
                tex.width = w;
                tex.height = h;
            }

            return tex;
        }

        DecodedTextureData loadDecoded(const std::string& path) {
            auto bytes = readBytes(path, MissingFile::Warn);
            if (!bytes || bytes->empty()) return {};
            return TextureDecoder::decodeTextureData(bytes->data(), bytes->size());
        }
    };
}
