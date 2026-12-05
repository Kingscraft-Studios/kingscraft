#pragma once

#include "common/StringUtils.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

namespace kc::common {

    // Returns directory/base+extension, or directory/base<separator>N+extension
    // for the first N >= 1 whose path does not exist yet. Used to rotate logs
    // and reports without overwriting an archive created on the same day.
    inline std::filesystem::path uniqueArchivePath(
        const std::filesystem::path& directory,
        std::string_view base,
        std::string_view extension,
        char suffixSeparator = '-') {
        std::error_code error;
        std::filesystem::path candidate =
            directory / StringUtils::build("{}{}", base, extension);

        for (unsigned suffix = 1; std::filesystem::exists(candidate, error); ++suffix) {
            error.clear();
            candidate = directory /
                StringUtils::build("{}{}{}{}", base, suffixSeparator, suffix, extension);
        }

        return candidate;
    }

} // namespace kc::common
