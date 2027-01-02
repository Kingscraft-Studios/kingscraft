#include "engine/Renderer/UI/Engine/UiStylePoolCache.hpp"

#include <algorithm>
#include <functional>
#include <unordered_map>

namespace kc::engine {

    bool UiStylePoolCache::equalGpuStyles(const GpuStyle& left, const GpuStyle& right) {
        for (int i = 0; i < 4; ++i) {
            if (left.color1[i] != right.color1[i] ||
                left.color2[i] != right.color2[i] ||
                left.params[i] != right.params[i]) {
                return false;
            }
        }
        return true;
    }

    std::size_t UiStylePoolCache::hashGpuStyle(const GpuStyle& style) {
        std::size_t hash = 0;
        const auto combine = [&hash](float value) {
            const std::size_t componentHash = std::hash<float>{}(value);
            hash ^= componentHash + 0x9e3779b9u + (hash << 6) + (hash >> 2);
        };
        for (int i = 0; i < 4; ++i) {
            combine(style.color1[i]);
            combine(style.color2[i]);
            combine(style.params[i]);
        }
        return hash;
    }

    UiStylePoolCache::GpuStylePoolSnapshot UiStylePoolCache::buildGpuStylePoolSnapshot(
        const std::vector<GpuStyle>& sourceStyles,
        const std::vector<bool>& sourceAllocated,
        GpuStyleHash hashStyle) {
        GpuStylePoolSnapshot snapshot;
        snapshot.sourceToGpu.assign(sourceStyles.size(), 0);
        if (sourceStyles.empty()) return snapshot;

        snapshot.styles.push_back(sourceStyles[0]);
        std::unordered_map<std::size_t, std::vector<uint32_t>> hashBuckets;
        hashBuckets[hashStyle(snapshot.styles[0])].push_back(0);

        for (std::size_t sourceIndex = 1; sourceIndex < sourceStyles.size(); ++sourceIndex) {
            if (sourceIndex >= sourceAllocated.size() || !sourceAllocated[sourceIndex]) continue;

            const GpuStyle& candidate = sourceStyles[sourceIndex];
            const std::size_t hash = hashStyle(candidate);
            auto& bucket = hashBuckets[hash];
            uint32_t gpuIndex = 0xFFFFFFFFu;
            for (const uint32_t existingIndex : bucket) {
                if (equalGpuStyles(candidate, snapshot.styles[existingIndex])) {
                    gpuIndex = existingIndex;
                    break;
                }
            }

            if (gpuIndex == 0xFFFFFFFFu) {
                gpuIndex = static_cast<uint32_t>(snapshot.styles.size());
                snapshot.styles.push_back(candidate);
                bucket.push_back(gpuIndex);
            }
            snapshot.sourceToGpu[sourceIndex] = gpuIndex;
        }
        return snapshot;
    }

    UiStylePoolCache::GpuStylePoolSnapshot UiStylePoolCache::buildGpuStylePoolSnapshot(
        const std::vector<GpuStyle>& sourceStyles,
        const std::vector<bool>& sourceAllocated) {
        return buildGpuStylePoolSnapshot(sourceStyles, sourceAllocated, UiStylePoolCache::hashGpuStyle);
    }

    void UiStylePoolCache::remapElementStyleRange(
        const std::vector<uint32_t>& sourceStyles,
        const std::vector<uint32_t>& sourceToGpu,
        std::vector<uint32_t>& gpuStyles,
        std::size_t firstElement,
        std::size_t endElement) {
        if (gpuStyles.size() < sourceStyles.size()) gpuStyles.resize(sourceStyles.size(), 0);
        const std::size_t end = std::min({endElement, sourceStyles.size(), gpuStyles.size()});
        for (std::size_t element = firstElement; element < end; ++element) {
            const uint32_t sourceStyle = sourceStyles[element];
            gpuStyles[element] = sourceStyle < sourceToGpu.size()
                ? sourceToGpu[sourceStyle]
                : 0;
        }
    }

    void UiStylePoolCache::remapElementStyles(
        const std::vector<uint32_t>& sourceStyles,
        const std::vector<uint32_t>& sourceToGpu,
        std::vector<uint32_t>& gpuStyles) {
        gpuStyles.resize(sourceStyles.size(), 0);
        UiStylePoolCache::remapElementStyleRange(
            sourceStyles, sourceToGpu, gpuStyles, 0, sourceStyles.size());
    }

} // namespace kc::engine