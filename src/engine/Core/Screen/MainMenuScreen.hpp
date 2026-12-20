#pragma once

#include "engine/Core/Screen/Screen.hpp"
#include "engine/Input/ActionRouter.hpp"
#include "engine/Renderer/Frame/FrameScene.hpp"
#include "engine/Core/Threading/Threads/RenderThread.hpp"
#include "engine/Renderer/UI/UiWrapper.hpp"
#include "engine/Renderer/UI/Elements/UiTextBlock.hpp"
#include "engine/Renderer/UI/Elements/UiButton.hpp"
#include "engine/Renderer/UI/Elements/UiGradientRect.hpp"
#include "engine/Renderer/UI/Elements/UiRect.hpp"

namespace kc::engine {

    class MainMenuScreen : public Screen {
    public:
        // The router is injected: MainMenuScreen is created from Kingscraft::start()
        // before Runtime::kingscraft is published, so it must not look the
        // router up through Runtime during init().
        explicit MainMenuScreen(ActionRouter& actions) : actions_(&actions) {}

        void init() override;
        void tick(double) override {}
        void render(FrameScene& scene) override;
        void cleanup() override;

    private:
        void createBackground();
        void createTitle();
        void createButtons();

        // Main menu owns the raw-text UI capture, so text fields/UI key
        // handling work here without an explicit layer toggle.
        ActionRouter* actions_ = nullptr;
        ContextHandle uiContext_;

        UiWrapper& uiSystem_ = Runtime::get().renderThread->getUI();
        VkExtent2D extent_ = Runtime::get().renderThread->getRenderer().getExtent();
        UiGradientRect background_;
        UiRect selectionBarEnter_;
        UiRect selectionBarQuit_;
        UiTextBlock title_;
        UiTextBlock subtitle_;
        UiButton enterWorldButton_;
        UiButton quitButton_;
    };

} // namespace kc::engine
