#pragma once

#include "engine/Core/Screen/Screen.hpp"
#include <functional>
#include <memory>
#include <tuple>
#include <utility>

namespace kc::engine {

    class ScreenManager {
    public:
        ScreenManager() = default;
        // Screens own raw pointers registered in UiWrapper::elements; destroying
        // a screen without cleanup() leaves dangling pointers that the render
        // thread's final tick happily dereferences (startup/shutdown race). Always
        // tear the active screen down before it is freed.
        ~ScreenManager() { cleanup(); }

        template<typename T, typename... Args>
        void setScreen(Args&&... args) {
            if (currentScreen) currentScreen->cleanup();
            currentScreen = std::make_shared<T>(std::forward<Args>(args)...);
            currentScreen->init();
        }

        // Defers a screen transition until the current tick() has returned.
        // Use this when the switch is requested from inside the active screen's
        // own tick/handler: the old screen must not be destroyed while its
        // method is still on the stack.
        template<typename T, typename... Args>
        void queueScreen(Args&&... args) {
            // tuple<Args...> preserves lvalue references (e.g. ActionRouter&)
            // and stores by value otherwise.
            auto stored = std::tuple<Args...>(std::forward<Args>(args)...);
            pending = [stored = std::move(stored)]() mutable -> std::shared_ptr<Screen> {
                return std::apply([](auto&&... unpacked) -> std::shared_ptr<Screen> {
                    return std::make_shared<T>(
                        std::forward<decltype(unpacked)>(unpacked)...);
                }, std::move(stored));
            };
        }

        Screen* getCurrent() { return currentScreen.get(); }

        template<typename T>
        std::shared_ptr<T> getCurrentShared() const {
            return std::dynamic_pointer_cast<T>(currentScreen);
        }

        void tick(double dt) {
            if (currentScreen) currentScreen->tick(dt);
            applyPending();
        }
        void render(FrameScene& scene) { if (currentScreen) currentScreen->render(scene); }
        void cleanup() { if (currentScreen) { currentScreen->cleanup(); currentScreen.reset(); } }
        bool hasScreen() const { return currentScreen != nullptr; }

    private:
        void applyPending() {
            if (!pending) return;
            auto factory = std::move(pending);
            pending = nullptr;
            if (currentScreen) {
                currentScreen->cleanup();
                currentScreen.reset();
            }
            currentScreen = factory();
            if (currentScreen) currentScreen->init();
        }

        std::shared_ptr<Screen> currentScreen;
        std::function<std::shared_ptr<Screen>()> pending;
    };

} // namespace kc::engine
