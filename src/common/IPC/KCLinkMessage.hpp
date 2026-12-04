#pragma once

#include <KCLink/Message.hpp>

#include "common/Serialization/BinaryReader.hpp"
#include "common/Serialization/BinaryWriter.hpp"

#include <cstdint>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace kc::common::ipc {

    // Application-level message envelope carried by a KCLink Message.
    //
    // KCLink itself only transports opaque bytes. This layer adds typed
    // messages without a central enum or switch: every concrete message
    // declares a stable string type name and registers its decoder in its own
    // translation unit. Adding a message therefore does not require editing
    // any other message type.
    //
    // Wire layout:
    //     [length-prefixed type name][message-specific body]
    //
    // The same payload is used for one-way messages, requests and responses.
    // KCLink carries the request/response kind and request id at the transport
    // layer; this class only describes the application payload.
    class KCLinkMessage {
    public:
        using Ptr = std::unique_ptr<KCLinkMessage>;
        using Decoder = Ptr (*)(BinaryReader&);

        virtual ~KCLinkMessage() = default;

        KCLinkMessage(const KCLinkMessage&) = delete;
        KCLinkMessage& operator=(const KCLinkMessage&) = delete;

        virtual std::string_view typeName() const noexcept = 0;

        link::Message toLinkMessage() const;

        // Returns nullptr when the envelope is malformed or the type is not
        // registered. Callers should log and ignore the message.
        static Ptr fromLinkMessage(const link::Message& message);

        template <typename T>
        const T* as() const noexcept {
            return dynamic_cast<const T*>(this);
        }

        template <typename T>
        T* as() noexcept {
            return dynamic_cast<T*>(this);
        }

        // Registers a concrete message type. Intended to be called once from
        // the message's own .cpp:
        //
        //     namespace {
        //         [[maybe_unused]] const bool registered =
        //             KCLinkMessage::registerMessage<LogMessage>();
        //     }
        template <typename T>
        static bool registerMessage() {
            const auto result =
                decoderRegistry().emplace(T::kTypeName, &T::decode);
            return result.second;
        }

    protected:
        KCLinkMessage() = default;

        virtual void encodeBody(BinaryWriter& writer) const = 0;

    private:
        static std::unordered_map<std::string_view, Decoder>& decoderRegistry();
    };

} // namespace kc::common::ipc
