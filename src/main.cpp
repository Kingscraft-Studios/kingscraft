#include <charconv>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

#include "engine/GameEngineMain.hpp"
#include "watchdog/WatchdogMain.hpp"

int main(int argc, char* argv[]) {
    if (argc == 1) {
        return kc::watchdog::WatchdogMain::initialize();
    }

    constexpr std::string_view engineFlag = "--gamengine";
    constexpr std::string_view ipcPrefix = "--ipcfile=";
    constexpr std::string_view uptimePrefix = "--uptimeorigin=";

    bool runGameEngine = false;
    std::string ipcFilePath;
    std::optional<std::int64_t> uptimeOriginNs;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];

        if (arg == engineFlag) {
            runGameEngine = true;
        } else if (arg.starts_with(ipcPrefix)) {
            ipcFilePath = arg.substr(ipcPrefix.size());
        } else if (arg.starts_with(uptimePrefix)) {
            const std::string_view value = arg.substr(uptimePrefix.size());
            std::int64_t nanoseconds = 0;
            const auto [end, error] = std::from_chars(
                value.data(), value.data() + value.size(), nanoseconds);
            if (error != std::errc{} || end != value.data() + value.size()) {
                std::cerr << "Invalid --uptimeorigin value: " << value << '\n';
                return 2;
            }
            uptimeOriginNs = nanoseconds;
        } else {
            std::cerr << "Unknown argument: " << arg << '\n';
            return 2;
        }
    }

    if (!runGameEngine) {
        std::cerr << "Use --gamengine to start the game engine.\n";
        return 2;
    }

    if (ipcFilePath.empty()) {
        std::cerr << "--gamengine requires --ipcfile=<path/to/file.sock>\n";
        return 2;
    }

    return kc::engine::GameEngineMain::initialize(ipcFilePath, uptimeOriginNs);
}
