#pragma once

#include "engine/Renderer/UI/Engine/UiStyle.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace kc::engine {

    class UiStylePoolCache {
    public:
        struct GpuStylePoolSnapshot {
            std::vector<GpuStyle> styles;
            std::vector<uint32_t> sourceToGpu;
        };

        using GpuStyleHash = std::size_t (*)(const GpuStyle&);

        UiStylePoolCache() = delete;

        static GpuStylePoolSnapshot buildGpuStylePoolSnapshot(
            const std::vector<GpuStyle>& sourceStyles,
            const std::vector<bool>& sourceAllocated,
            GpuStyleHash hashStyle);

        static GpuStylePoolSnapshot buildGpuStylePoolSnapshot(
            const std::vector<GpuStyle>& sourceStyles,
            const std::vector<bool>& sourceAllocated);

        static void remapElementStyleRange(
            const std::vector<uint32_t>& sourceStyles,
            const std::vector<uint32_t>& sourceToGpu,
            std::vector<uint32_t>& gpuStyles,
            std::size_t firstElement,
            std::size_t endElement);

        static void remapElementStyles(
            const std::vector<uint32_t>& sourceStyles,
            const std::vector<uint32_t>& sourceToGpu,
            std::vector<uint32_t>& gpuStyles);

    private:
        static bool equalGpuStyles(const GpuStyle& left, const GpuStyle& right);
        static std::size_t hashGpuStyle(const GpuStyle& style);
    };

} // namespace kc::engine