#pragma once

#include "engine/Renderer/UI/Overlay/UiOverlay.hpp"
#include "engine/Renderer/UI/Engine/UiStyleHandle.hpp"
#include "engine/Renderer/UI/Elements/UiRect.hpp"
#include "engine/Renderer/UI/Elements/UiTextBlock.hpp"
#include "engine/Renderer/UI/Elements/UiButton.hpp"
#include "engine/Renderer/UI/Elements/UiGroup.hpp"

namespace kc::engine {

    class UiWrapper;

    class UiDeathScreenOverlay : public UiOverlay {
    public:
        UiDeathScreenOverlay() = default;
        ~UiDeathScreenOverlay() = default;

        UiDeathScreenOverlay(const UiDeathScreenOverlay&) = delete;
        UiDeathScreenOverlay& operator=(const UiDeathScreenOverlay&) = delete;

        void init(UiWrapper& ui, float screenW, float screenH) override;
        void cleanup(UiWrapper& ui) override;

        void show(UiWrapper& ui);
        void hide(UiWrapper& ui);

        void resize(float screenW, float screenH) override;

    private:
        float screenW_ = 0.0f;
        float screenH_ = 0.0f;

        UiGroup group_;
        UiRect tint_;
        UiRect buttonBg_;
        UiTextBlock title_;
        UiButton respawnButton_;

        UiStyleHandle tintStyle_;
        UiStyleHandle titleStyle_;
        UiStyleHandle btnFontStyle_;
        UiStyleHandle btnFontHoverStyle_;
        UiStyleHandle buttonBgStyle_;
    };

} // namespace kc::engine
