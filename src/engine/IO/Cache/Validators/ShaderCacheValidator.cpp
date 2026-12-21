#include "engine/IO/Cache/Validators/ShaderCacheValidator.hpp"

#include "common/Versions.hpp"

#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

namespace kc::engine {
    bool ShaderCacheValidator::validate(const ShaderCacheHeader& header,
                                        const std::array<uint8_t, 16>& sourceHash) const {
        if (header.magic != common::Magics::SHADER_CACHE_MAGIC) {
            LogUtils::warn(ThreadName::Engine,
                "Shaders", StringUtils::build("Rejected: Invalid Magic. Expected: {}", common::Magics::SHADER_CACHE_MAGIC));
            return false;
        }

        if (header.version != common::Versions::SHADER_CACHE_VERSION) {
            LogUtils::info(ThreadName::Engine,
                "Shaders", StringUtils::build("Rejected: Cache Version Mismatch. Expected: {}", common::Versions::SHADER_CACHE_VERSION));
            return false;
        }

        if (header.sourceHash != sourceHash) {
            LogUtils::info(ThreadName::Engine, "Shaders", "Rejected: Source Changed");
            return false;
        }

        return true;
    }
}
