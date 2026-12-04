#pragma once

#include "common/IPC/KCLinkMessage.hpp"

#include <string>
#include <string_view>
#include <utility>

namespace kc::common::ipc {

    // Shared base for messages whose payload is one formatted string. Concrete
    // messages may use the default text-only body or add their own fields
    // around it by overriding encodeBody() and calling writeText().
    class TextMessage : public KCLinkMessage {
    public:
        const std::string& text() const noexcept { return text_; }

    protected:
        explicit TextMessage(std::string text) : text_(std::move(text)) {}

        void writeText(BinaryWriter& writer) const { writer.str(text_); }

        void encodeBody(BinaryWriter& writer) const override { writeText(writer); }

    private:
        std::string text_;
    };

} // namespace kc::common::ipc
