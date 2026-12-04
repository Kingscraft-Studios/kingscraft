#include "common/IPC/Messages/ControlMessages.hpp"

#include <memory>

namespace kc::common::ipc {
    namespace {
        [[maybe_unused]] const bool pingRegistered =
            KCLinkMessage::registerMessage<PingMessage>();
        [[maybe_unused]] const bool pongRegistered =
            KCLinkMessage::registerMessage<PongMessage>();
    }

    KCLinkMessage::Ptr PingMessage::decode(BinaryReader&) {
        return std::make_unique<PingMessage>();
    }

    KCLinkMessage::Ptr PongMessage::decode(BinaryReader&) {
        return std::make_unique<PongMessage>();
    }

} // namespace kc::common::ipc
