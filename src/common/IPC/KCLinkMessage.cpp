#include "common/IPC/KCLinkMessage.hpp"

#include <string>
#include <string_view>

namespace kc::common::ipc {

    std::unordered_map<std::string_view, KCLinkMessage::Decoder>&
    KCLinkMessage::decoderRegistry() {
        static std::unordered_map<std::string_view, Decoder> registry;
        return registry;
    }

    link::Message KCLinkMessage::toLinkMessage() const {
        std::vector<char> payload;
        BinaryWriter writer(payload);

        writer.str(typeName());
        encodeBody(writer);

        return link::Message(
            std::vector<std::uint8_t>(payload.begin(), payload.end()));
    }

    KCLinkMessage::Ptr KCLinkMessage::fromLinkMessage(const link::Message& message) {
        const auto& payload = message.payload();
        if (payload.empty()) return nullptr;

        BinaryReader reader(
            reinterpret_cast<const char*>(payload.data()), payload.size());

        std::string typeName;
        if (!reader.str(typeName)) return nullptr;

        const auto& registry = decoderRegistry();
        const auto it = registry.find(std::string_view(typeName));
        if (it == registry.end()) return nullptr;

        Ptr decoded = it->second(reader);
        if (!decoded || !reader.ok()) return nullptr;

        return decoded;
    }

} // namespace kc::common::ipc
