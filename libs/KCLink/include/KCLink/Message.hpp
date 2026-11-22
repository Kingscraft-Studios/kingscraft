#pragma once

#include <KCLink/Export.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace kc::link {

    namespace detail {
        struct ConnectionCore;
    }

    using RequestId = std::uint64_t;

    enum class MessageKind : std::uint8_t {
        OneWay,
        Request,
        Response
    };

    // KCLink transports opaque bytes; applications define what they mean.
    // fromText/asText are conveniences for the common string payload case.
    // Request/Response messages carry a RequestId that KCLink uses to route
    // replies to the matching pending request.
    class Message {
    public:
        Message() = default;
        KCLINK_API explicit Message(std::vector<std::uint8_t> payload);

        KCLINK_API static Message fromText(std::string_view text);
        KCLINK_API std::string asText() const;

        KCLINK_API static Message request(RequestId id, std::vector<std::uint8_t> payload);
        KCLINK_API static Message response(RequestId id, std::vector<std::uint8_t> payload);

        KCLINK_API MessageKind kind() const noexcept;
        KCLINK_API RequestId requestId() const noexcept;

        KCLINK_API const std::vector<std::uint8_t>& payload() const noexcept;
        KCLINK_API std::vector<std::uint8_t>& payload() noexcept;

    private:
        void setMetadata(MessageKind kind, RequestId id) noexcept;

        std::vector<std::uint8_t> data;
        MessageKind kind_ = MessageKind::OneWay;
        RequestId requestId_ = 0;

        friend struct detail::ConnectionCore;
    };

}
