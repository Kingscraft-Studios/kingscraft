#pragma once

#include <string>

namespace kc::common::platform {

    struct CursorThemeSettings {
        std::string theme;
        std::string size;
        std::string source;
    };

    // Applies platform cursor settings and returns a diagnostic description.
    CursorThemeSettings initializeCursorTheme();

} // namespace kc::common::platform