#include "engine/IO/Validators/Cache/PipelineCacheValidator.hpp"

#include "common/Versions.hpp"

#include "engine/IO/Cache/Constants/PipelineCacheConstants.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

namespace kc::engine {
    bool PipelineCacheValidator::validate(const PipelineCacheHeader& header) {

        // validate the Magic
        if (header.magic != common::Magics::PIPELINE_CACHE_MAGIC) {
            LogUtils::error(ThreadName::Engine, "Cache", StringUtils::build("Failed: Invalid Magic. Expected: {}", common::Magics::PIPELINE_CACHE_MAGIC));
            return false;
        }

        // validate the Pipeline Version
        if (header.version != common::Versions::PIPELINE_CACHE_VERSION) {
            LogUtils::error(ThreadName::Engine, "Cache", StringUtils::build("Failed: Cache Version Mismatch. Expected: {}", common::Versions::PIPELINE_CACHE_VERSION));
            return false;
        }

        if (std::string_view(header.engineVersion.data()) != common::Versions::ENGINE_VERSION) {
            LogUtils::error(ThreadName::Engine, "Cache", StringUtils::build("Failed: Engine Version Mismatch. Expected: {}", common::Versions::ENGINE_VERSION));
            return false;
        }

        readyForVulkanValidationStep = true;

        return true;
    }

    bool PipelineCacheValidator::validateVulkan(const PipelineCacheValidationInfo &validator, const PipelineCacheHeader& header) {
        if (!readyForVulkanValidationStep) {
            LogUtils::error(ThreadName::Engine, "Cache", "validateVulkan() called before validate()");
            return false;
        }

        // validate vendorID
        if (header.vendorID != validator.vendorID) {
            LogUtils::error(ThreadName::Engine, "Cache", "Rejected: Vendor ID mismatch");
            return false;
        }

        // validate DeviceID
        if (header.deviceID != validator.deviceID) {
            LogUtils::error(ThreadName::Engine, "Cache", "Rejected: Device ID mismatch");
            return false;
        }

        if (header.driverVersion != validator.driverVersion) {
            LogUtils::error(ThreadName::Engine, "Cache", "Rejected: Driver version mismatch");
            return false;
        }

        // validate Pipeline Cache UUID
        if (header.pipelineCacheUUID != validator.pipelineCacheUUID) {
            LogUtils::error(ThreadName::Engine, "Cache", "Rejected: Pipeline Cache UUID mismatch");
            return false;
        }

        LogUtils::info(ThreadName::Engine, "Cache", StringUtils::build(
            "Validation passed (Device {}, Driver {}), reusing cached pipelines.",
            validator.deviceName, validator.driverName));
        return true;
    }
}
