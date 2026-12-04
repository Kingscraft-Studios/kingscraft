#include "common/IPC/Messages/LogMessage.hpp"

#include <cstdint>
#include <memory>
#include <utility>

namespace kc::common::ipc {
    namespace {
        [[maybe_unused]] const bool registered =
            KCLinkMessage::registerMessage<LogMessage>();
    }

    LogMessage::LogMessage(LogLevel level, std::string formattedMessage)
        : TextMessage(std::move(formattedMessage)), level_(level) {}

    void LogMessage::encodeBody(BinaryWriter& writer) const {
        writer.u8(static_cast<std::uint8_t>(level_));
        writeText(writer);
    }

    KCLinkMessage::Ptr LogMessage::decode(BinaryReader& reader) {
        std::uint8_t level = 0;
        if (!reader.u8(level)) return nullptr;

        std::string formattedMessage;
        if (!reader.str(formattedMessage)) return nullptr;

        return std::make_unique<LogMessage>(
            static_cast<LogLevel>(level), std::move(formattedMessage));
    }

} // namespace kc::common::ipc
