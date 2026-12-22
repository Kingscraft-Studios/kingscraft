#include "common/Platform/CursorTheme.hpp"

#include <climits>
#include <cstdlib>
#include <fstream>
#include <string>
#include <utility>

namespace kc::common::platform {
    namespace {
        struct KdeCursorSettings {
            std::string theme;
            std::string size;
        };

        void trim(std::string& value) {
            const auto first = value.find_first_not_of(" \t\r");
            if (first == std::string::npos) {
                value.clear();
                return;
            }
            value = value.substr(first, value.find_last_not_of(" \t\r") - first + 1);
        }

        KdeCursorSettings readKdeCursorSettings() {
            const char* configHome = std::getenv("XDG_CONFIG_HOME");
            const char* home = std::getenv("HOME");
            std::string configDirectory;
            if (configHome && *configHome) {
                configDirectory = configHome;
            } else if (home && *home) {
                configDirectory = std::string(home) + "/.config";
            } else {
                return {};
            }

            std::ifstream config(configDirectory + "/kcminputrc");
            if (!config) return {};

            KdeCursorSettings settings;
            std::string line;
            bool inMouseGroup = false;
            while (std::getline(config, line)) {
                trim(line);
                if (line.empty() || line.front() == '#' || line.front() == ';') continue;
                if (line.front() == '[' && line.back() == ']') {
                    inMouseGroup = line == "[Mouse]";
                    continue;
                }
                if (!inMouseGroup) continue;

                const auto separator = line.find('=');
                if (separator == std::string::npos) continue;
                std::string key = line.substr(0, separator);
                std::string value = line.substr(separator + 1);
                trim(key);
                trim(value);
                if (key == "cursorTheme") settings.theme = std::move(value);
                else if (key == "cursorSize") settings.size = std::move(value);
            }
            return settings;
        }

        bool validCursorSize(const std::string& value) {
            char* end = nullptr;
            const long size = std::strtol(value.c_str(), &end, 10);
            return end != value.c_str() && *end == '\0' && size > 0 && size < INT_MAX;
        }
    }

    CursorThemeSettings initializeCursorTheme() {
        const bool missingTheme = std::getenv("XCURSOR_THEME") == nullptr;
        const bool missingSize = std::getenv("XCURSOR_SIZE") == nullptr;
        bool applied = false;
        if (missingTheme || missingSize) {
            const KdeCursorSettings settings = readKdeCursorSettings();
            if (missingTheme && !settings.theme.empty() &&
                setenv("XCURSOR_THEME", settings.theme.c_str(), 0) == 0) {
                applied = true;
            }
            if (missingSize && validCursorSize(settings.size) &&
                setenv("XCURSOR_SIZE", settings.size.c_str(), 0) == 0) {
                applied = true;
            }
        }

        const char* theme = std::getenv("XCURSOR_THEME");
        const char* size = std::getenv("XCURSOR_SIZE");
        return {theme ? theme : "(default)", size ? size : "(default)",
                applied ? "KDE kcminputrc fallback" : ""};
    }

} // namespace kc::common::platform