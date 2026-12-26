#include "engine/Renderer/Vulkan/Pipeline/ShaderCompiler.hpp"

#include "shaderc/shaderc.h"
#include "shaderc/shaderc.hpp"

#include <cstring>

#include "engine/Core/Config/Constants.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

namespace kc::engine {

    // The vendored shaderc's shaderc_env_version enum tops out at Vulkan 1.3.
    static_assert(KC_VULKAN_VERSION_MINOR <= 3, "Vendored shaderc supports at most Vulkan 1.3");
    namespace {
        shaderc_shader_kind toShadercKind(ShaderStage stage) {
            switch (stage) {
                case ShaderStage::Vertex:   return shaderc_glsl_vertex_shader;
                case ShaderStage::Fragment: return shaderc_glsl_fragment_shader;
                case ShaderStage::Compute:  return shaderc_glsl_compute_shader;
            }
            return shaderc_glsl_infer_from_source;
        }
    }

    std::optional<ShaderStage> ShaderCompiler::stageFromExtension(const std::string& path) {
        return shaderStageFromExtension(path);
    }

    std::optional<std::vector<char>> ShaderCompiler::compile(const std::string& source,
                                                             ShaderStage stage,
                                                             const std::string& name,
                                                             const ShaderCompilerOptions& options) const {
        shaderc::Compiler compiler;
        shaderc::CompileOptions compileOptions;

        const uint32_t version = options.vulkanVersion != 0
                                     ? options.vulkanVersion
                                     : VULKAN_API_VERSION;
        compileOptions.SetTargetEnvironment(shaderc_target_env_vulkan, version);
        compileOptions.SetOptimizationLevel(options.optimize
                                                ? shaderc_optimization_level_performance
                                                : shaderc_optimization_level_zero);

        const auto result = compiler.CompileGlslToSpv(source,
                                                      toShadercKind(stage),
                                                      name.c_str(),
                                                      options.entryPoint.c_str(),
                                                      compileOptions);

        if (result.GetCompilationStatus() != shaderc_compilation_status_success) {
            LogUtils::error(ThreadName::Engine,
                "Shaders", StringUtils::build("Failed to compile {}: {}",
                                     name, result.GetErrorMessage()));
            return std::nullopt;
        }

        if (result.GetNumWarnings() > 0) {
            LogUtils::warn(ThreadName::Engine,
                "Shaders", StringUtils::build("{} compiled with {} warning(s)",
                                     name, result.GetNumWarnings()));
        }

        const std::vector<uint32_t> spirv(result.cbegin(), result.cend());

        std::vector<char> bytes(spirv.size() * sizeof(uint32_t));
        std::memcpy(bytes.data(), spirv.data(), bytes.size());

        return bytes;
    }
}
