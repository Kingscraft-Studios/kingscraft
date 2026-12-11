#include "engine/Renderer/UI/Overlay/UiDeathScreenOverlay.hpp"

#include "engine/Core/Config/Constants.hpp"
#include "engine/Renderer/UI/UiWrapper.hpp"
#include "engine/Renderer/UI/Engine/UiStyle.hpp"

namespace kc::engine {

    void UiDeathScreenOverlay::init(UiWrapper& ui, float screenW, float screenH) {
        screenW_ = screenW;
        screenH_ = screenH;

        tintStyle_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Solid,
            .color1 = DEATH_TINT,
        });
        titleStyle_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Font,
            .color1 = DEATH_RED,
        });
        btnFontStyle_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Font,
            .color1 = DEATH_RED,
        });
        btnFontHoverStyle_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Font,
            .color1 = {1.0f, 1.0f, 1.0f, 1.0f},
        });

        tint_.setFillParent();
        tint_.setStyleIndex(tintStyle_.index());
        tint_.setName("DeathTint");
        tint_.setVisible(false);
        group_.add(&tint_);

        buttonBg_.setAnchor({0.5f, 0.5f}, {-140.0f, -25.0f});
        buttonBg_.setSize({280.0f, 50.0f});
        buttonBgStyle_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Solid,
            .color1 = BLOOD_DARK_TRANSP,
        });
        buttonBg_.setStyleIndex(buttonBgStyle_.index());
        buttonBg_.setName("RespawnButtonBg");
        buttonBg_.setVisible(false);
        group_.add(&buttonBg_);

        title_.setAnchor({0.5f, 0.35f}, {0.0f, 0.0f});
        title_.setNormalizedSize({0.6f, 0.12f});
        title_.setText("YOU DIED");
        title_.setFont("default");
        title_.setFontSize(80.0f);
        title_.setColor(DEATH_RED);
        title_.setStyleIndex(titleStyle_.index());
        title_.setName("DeathTitle");
        title_.setVisible(false);
        group_.add(&title_);

        respawnButton_.setAnchor({0.5f, 0.5f}, {-140.0f, -25.0f});
        respawnButton_.setSize({280.0f, 50.0f});
        respawnButton_.setText("RESPAWN");
        respawnButton_.setFont("default");
        respawnButton_.setFontSize(28.0f);
        respawnButton_.setNormalColor(TRANSPARENT);
        respawnButton_.setHoverColor(TRANSPARENT);
        respawnButton_.setNormalTextColor(DEATH_RED);
        respawnButton_.setHoverTextColor({1.0f, 1.0f, 1.0f, 1.0f});
        respawnButton_.setStyleIndex(btnFontStyle_.index());
        respawnButton_.setHoverStyleIndex(btnFontHoverStyle_.index());
        respawnButton_.setHandlerName(BTN_RESPAWN);
        respawnButton_.setName("RespawnButton");
        respawnButton_.setVisible(false);
        group_.add(&respawnButton_);

        group_.addToWrapper(ui);
    }

    void UiDeathScreenOverlay::cleanup(UiWrapper& ui) {
        group_.removeFromWrapper(ui);
    }

    void UiDeathScreenOverlay::show(UiWrapper& ui) {
        UiGuard guard(ui);
        group_.setVisible(true);
        tint_.updateLayout(screenW_, screenH_);
        buttonBg_.updateLayout(screenW_, screenH_);
        title_.updateLayout(screenW_, screenH_);
        respawnButton_.updateLayout(screenW_, screenH_);
    }

    void UiDeathScreenOverlay::hide(UiWrapper& ui) {
        UiGuard guard(ui);
        group_.setVisible(false);
    }

    void UiDeathScreenOverlay::resize(float screenW, float screenH) {
        screenW_ = screenW;
        screenH_ = screenH;
    }

} // namespace kc::engine
