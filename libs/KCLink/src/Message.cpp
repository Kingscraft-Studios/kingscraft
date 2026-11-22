#include <KCLink/Message.hpp>

namespace kc::link {

    Message::Message(std::vector<std::uint8_t> payload) : data(std::move(payload)) {}

    Message Message::fromText(std::string_view text) {
        return Message(std::vector<std::uint8_t>(text.begin(), text.end()));
    }

    Message Message::request(RequestId id, std::vector<std::uint8_t> payload) {
        Message message(std::move(payload));
        message.setMetadata(MessageKind::Request, id);
        return message;
    }

    Message Message::response(RequestId id, std::vector<std::uint8_t> payload) {
        Message message(std::move(payload));
        message.setMetadata(MessageKind::Response, id);
        return message;
    }

    MessageKind Message::kind() const noexcept { return kind_; }

    RequestId Message::requestId() const noexcept { return requestId_; }

    std::string Message::asText() const {
        return std::string(data.begin(), data.end());
    }

    const std::vector<std::uint8_t>& Message::payload() const noexcept { return data; }
    std::vector<std::uint8_t>& Message::payload() noexcept { return data; }

    void Message::setMetadata(MessageKind kind, RequestId id) noexcept {
        kind_ = kind;
        requestId_ = id;
    }

}
