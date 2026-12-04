#pragma once

#include <ctime>
#include <filesystem>
#include <optional>

namespace kc::common::platform {

    // Best-effort file creation/birth time. Falls back to last write time when
    // the filesystem or OS does not expose birth time.
    std::optional<std::time_t> creationTime(const std::filesystem::path& path);

} // namespace kc::common::platform
