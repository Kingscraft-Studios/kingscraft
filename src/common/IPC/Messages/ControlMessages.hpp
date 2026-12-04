#pragma once

#include "common/IPC/KCLinkMessage.hpp"

#include <string_view>

namespace kc::common::ipc {

    // Request/response health-check pair. The sender issues a Ping as a KCLink
    // request and the peer replies with a Pong response carrying the same
    // request id at the transport layer.
    class PingMessage final : public KCLinkMessage {
    public:
        static constexpr std::string_view kTypeName = "ping";

        std::string_view typeName() const noexcept override { return kTypeName; }

        static Ptr decode(BinaryReader&);

    protected:
        void encodeBody(BinaryWriter&) const override {}
    };

    class PongMessage final : public KCLinkMessage {
    public:
        static constexpr std::string_view kTypeName = "pong";

        std::string_view typeName() const noexcept override { return kTypeName; }

        static Ptr decode(BinaryReader&);

    protected:
        void encodeBody(BinaryWriter&) const override {}
    };

} // namespace kc::common::ipc
