#pragma once

#include "engine/Renderer/UI/Elements/UiElement.hpp"

namespace kc::engine {

    class UiTextBlock : public UiElement {
    public:
        UiTextBlock() = default;
        ~UiTextBlock() override = default;

        UiTextBlock(const UiTextBlock&) = delete;
        UiTextBlock& operator=(const UiTextBlock&) = delete;

        void render(UiEngine& engine) override;

        float getTextWidth(UiEngine& engine) const;
    };

} // namespace kc::engine
