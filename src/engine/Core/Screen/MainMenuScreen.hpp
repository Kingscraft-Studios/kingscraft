#pragma once

#include "engine/Core/Screen/Screen.hpp"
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
        explicit MainMenuScreen(Kingscraft& kingscraft) : Screen(kingscraft) {}

        void init() override;
        void tick(double) override {}
        void render(FrameScene& scene) override;
        void cleanup() override;

    private:
        void createBackground();
        void createTitle();
        void createButtons();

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
