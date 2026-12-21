#pragma once

#include "common/IO/BinaryReader.hpp"
#include "common/IO/BinaryWriter.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace kc::engine {
    constexpr const char* SHADER_SOURCE_DIR = "resources/shaders";
    constexpr const char* SHADER_CACHE_DIR  = "shaders"; // under cache/

    constexpr const char* SHADER_CACHE_FILE_EXTENSION = ".compiled.cache";

    enum class ShaderStage {
        Vertex,
        Fragment,
        Compute
    };

    // Maps a shader source path to the stage its extension implies. Shared by
    // discovery (ShaderTemplate) and compilation (ShaderCompiler) so the
    // accepted-extension list lives in one place.
    inline std::optional<ShaderStage> shaderStageFromExtension(std::string_view path) {
        if (path.ends_with(".vert")) return ShaderStage::Vertex;
        if (path.ends_with(".frag")) return ShaderStage::Fragment;
        if (path.ends_with(".comp")) return ShaderStage::Compute;
        return std::nullopt;
    }

    constexpr const char* shaderStageSuffix(ShaderStage stage) {
        switch (stage) {
            case ShaderStage::Vertex:   return "vert";
            case ShaderStage::Fragment: return "frag";
            case ShaderStage::Compute:  return "comp";
        }
        return "spv";
    }

    struct ShaderCacheHeader {
        static constexpr std::size_t kSerializedSize = 24;

        uint32_t magic = 0;
        uint32_t version = 0;
        std::array<uint8_t, 16> sourceHash{};

        void encode(common::BinaryWriter& writer) const {
            writer.u32(magic);
            writer.u32(version);
            writer.bytes(sourceHash.data(), sourceHash.size());
        }

        static bool decode(common::BinaryReader& reader, ShaderCacheHeader& header) {
            return reader.u32(header.magic) &&
                   reader.u32(header.version) &&
                   reader.bytes(header.sourceHash.data(), header.sourceHash.size());
        }
    };
    static_assert(sizeof(ShaderCacheHeader) == ShaderCacheHeader::kSerializedSize,
                  "ShaderCacheHeader layout must be stable");
}
