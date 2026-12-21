#include "engine/IO/Cache/Storage/PipelineCacheStorage.hpp"

#include "engine/IO/Cache/Constants/PipelineCacheConstants.hpp"
#include "engine/Core/Threading/Threads/IO.hpp"
#include "engine/Util/LogUtils.hpp"

namespace kc::engine {

    bool PipelineCacheStorage::load() {
        if (!IO::Get().getBuiltinTemplates().getCacheTemplate().readHeader(PIPELINE_CACHE_FILENAME, header_)) {
            LogUtils::info(ThreadName::Engine, "Cache", "No cache found, starting fresh.");
            return false;
        }

        if (!validator_.validate(header_)) {
            return false;
        }

        auto payload = IO::Get().getBuiltinTemplates().getCacheTemplate().readPayload(PIPELINE_CACHE_FILENAME, PipelineCacheHeader::kSerializedSize);
        if (!payload || payload->empty()) {
            LogUtils::warn(ThreadName::Engine, "Cache", "Cache payload is missing or empty.");
            return false;
        }

        payload_ = std::move(*payload);
        deviceValidated_ = false;

        return true;
    }

    void PipelineCacheStorage::setDeviceInfo(const PipelineCacheValidationInfo& info) {
        deviceInfo_ = info;
        deviceValidated_ = false;
    }

    const std::vector<char>& PipelineCacheStorage::getPipelineCache() {
        if (!deviceValidated_ && !payload_.empty()) {
            deviceValidated_ = true;
            if (!validator_.validateVulkan(deviceInfo_, header_)) {
                payload_.clear();
            }
        }
        return payload_;
    }

    void PipelineCacheStorage::save(const PipelineCacheHeader& header, const std::vector<char>& blob) {
        IO::Get().getBuiltinTemplates().getCacheTemplate().write(PIPELINE_CACHE_FILENAME, header, blob);
    }
}
