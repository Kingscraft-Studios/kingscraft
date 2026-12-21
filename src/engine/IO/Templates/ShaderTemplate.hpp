#pragma once
#include "engine/IO/Cache/Constants/ShaderCacheConstants.hpp"
#include "engine/IO/Templates/IOTemplateBase.hpp"

#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

#include <string>
#include <vector>

namespace kc::engine {
    // Compiled shader blobs (SPIR-V). Raw bytes in, raw bytes out: the
    // template owns the missing-file policy and reports failures so the
    // bootstrapper never has to.
    class ShaderTemplate final : public IOTemplateBase {
    public:
        explicit ShaderTemplate(DiskLayer& disk) : IOTemplateBase(disk) {}

        std::vector<char> load(const std::string& path) {
            auto bytes = readBytes(path, MissingFile::Warn);
            if (!bytes || bytes->empty()) {
                LogUtils::error(ThreadName::Engine,
                    "Shaders", StringUtils::build("Failed to load shader ({})", path));
                return {};
            }
            return std::move(*bytes);
        }

        // GLSL sources (relative to `root`) that shaderc can compile.
        std::vector<std::string> listSources(const std::string& root, bool recursive = true) const {
            std::vector<std::string> sources;
            for (const auto& rel : listFiles(root, recursive)) {
                if (shaderStageFromExtension(rel))
                    sources.push_back(rel);
            }

            return sources;
        }
    };
}
