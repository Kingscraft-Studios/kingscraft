#pragma once
#include <cstdint>
#include <optional>
#include <string>

namespace kc::engine {
    class GameEngineMain {
    public:
        // uptimeOriginNs is the Watchdog's steady-clock start time; when
        // present, Engine logs share the Watchdog's uptime timeline.
        static int initialize(const std::string& ipcPath,
                              std::optional<std::int64_t> uptimeOriginNs);
    };
}
