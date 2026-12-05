#pragma once
#include <cctype>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kc::common {
    class StringUtils {
    public:
        static std::string toLower(const std::string& value) {
            std::string out = value;
            for (char& c : out)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return out;
        }

        // Splits on '\n', dropping empty lines (including the trailing one a
        // final newline would otherwise produce).
        static std::vector<std::string> splitLines(const std::string& text) {
            std::vector<std::string> lines;
            std::size_t pos = 0;
            while (pos <= text.size()) {
                const std::size_t eol = text.find('\n', pos);
                std::string line = (eol == std::string::npos)
                    ? text.substr(pos)
                    : text.substr(pos, eol - pos);
                if (!line.empty()) lines.push_back(line);
                if (eol == std::string::npos) break;
                pos = eol + 1;
            }
            return lines;
        }

        template <typename... Args>
        static std::string build(std::format_string<Args...> fmt, Args&&... args) {
            return std::format(fmt, std::forward<Args>(args)...);
        }
    };
}
