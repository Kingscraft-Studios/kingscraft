#pragma once

#include "engine/Renderer/UI/Elements/UiElement.hpp"

namespace kc::engine {

    class UiGradientRect : public UiElement {
    public:
        UiGradientRect() = default;
        ~UiGradientRect() override = default;

        UiGradientRect(const UiGradientRect&) = delete;
        UiGradientRect& operator=(const UiGradientRect&) = delete;

        void render(UiEngine& engine) override;

        bool isFullscreenQuad() const override { return true; }
    };

} // namespace kc::engine
