#pragma once

#include "common/IPC/TextMessage.hpp"
#include "common/Logging/LogLevel.hpp"

#include <string>
#include <string_view>

namespace kc::common::ipc {

    // Carries the fully formatted log line. The level is kept alongside it so
    // the Watchdog can route WARN/ERROR terminal output to stderr without
    // parsing the formatted text.
    class LogMessage final : public TextMessage {
    public:
        static constexpr std::string_view kTypeName = "logger";

        LogMessage(LogLevel level, std::string formattedMessage);

        std::string_view typeName() const noexcept override { return kTypeName; }

        LogLevel level() const noexcept { return level_; }
        const std::string& formattedMessage() const noexcept { return text(); }

        static Ptr decode(BinaryReader& reader);

    protected:
        void encodeBody(BinaryWriter& writer) const override;

    private:
        LogLevel level_;
    };

} // namespace kc::common::ipc
