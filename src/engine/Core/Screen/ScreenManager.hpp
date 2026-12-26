#pragma once

#include "engine/Core/Screen/Screen.hpp"
#include <functional>
#include <memory>
#include <tuple>
#include <utility>

namespace kc::engine {

    class Kingscraft;

    class ScreenManager {
    public:
        explicit ScreenManager(Kingscraft& kingscraft) : kingscraft_(kingscraft) {}
        ~ScreenManager() { cleanup(); }

        // Single screen-transition entry point. When called from outside any
        // active screen method, the current screen is destroyed and the new one
        // is installed immediately. When called from inside a screen callback,
        // the switch is queued and applied once that callback returns, so a
        // screen is never destroyed while its own method is on the stack.
        template<typename T, typename... Args>
        void setScreen(Args&&... args) {
            if (activeCalls_ > 0) {
                queue<T>(std::forward<Args>(args)...);
                return;
            }
            activate<T>(std::forward<Args>(args)...);
        }

        Screen* getCurrent() { return currentScreen.get(); }

        template<typename T>
        std::shared_ptr<T> getCurrentShared() const {
            return std::dynamic_pointer_cast<T>(currentScreen);
        }

        void tick(double dt) {
            if (currentScreen) {
                ActiveScreenScope scope(*this);
                currentScreen->tick(dt);
            }
            applyPending();
        }
        void render(FrameScene& scene) {
            if (currentScreen) {
                ActiveScreenScope scope(*this);
                currentScreen->render(scene);
            }
        }
        void onMouseButton(int button, int action, int mods) {
            if (currentScreen) {
                ActiveScreenScope scope(*this);
                currentScreen->onMouseButton(button, action, mods);
            }
        }
        void onScroll(double dx, double dy) {
            if (currentScreen) {
                ActiveScreenScope scope(*this);
                currentScreen->onScroll(dx, dy);
            }
        }
        void cleanup() {
            pending = nullptr;
            destroyCurrent();
        }
        bool hasScreen() const { return currentScreen != nullptr; }

    private:
        struct ActiveScreenScope {
            ScreenManager& manager;
            explicit ActiveScreenScope(ScreenManager& m) : manager(m) { ++manager.activeCalls_; }
            ~ActiveScreenScope() { --manager.activeCalls_; }
        };

        template<typename T, typename... Args>
        void queue(Args&&... args) {
            // tuple<Args...> preserves lvalue references and stores by value
            // otherwise. Kingscraft& is injected by ScreenManager, not by callers.
            auto stored = std::tuple<Args...>(std::forward<Args>(args)...);
            pending = [this, stored = std::move(stored)]() mutable -> std::shared_ptr<Screen> {
                return std::apply([this](auto&&... unpacked) -> std::shared_ptr<Screen> {
                    return std::make_shared<T>(
                            kingscraft_, std::forward<decltype(unpacked)>(unpacked)...);
                }, std::move(stored));
            };
        }

        template<typename T, typename... Args>
        void activate(Args&&... args) {
            destroyCurrent();
            ActiveScreenScope scope(*this);
            currentScreen = std::make_shared<T>(kingscraft_, std::forward<Args>(args)...);
            currentScreen->init();
        }

        void destroyCurrent() {
            if (!currentScreen) return;
            {
                ActiveScreenScope scope(*this);
                currentScreen->cleanup();
            }
            currentScreen.reset();
        }

        void applyPending() {
            if (!pending) return;
            auto factory = std::move(pending);
            pending = nullptr;
            destroyCurrent();
            ActiveScreenScope scope(*this);
            currentScreen = factory();
            if (currentScreen) currentScreen->init();
        }

        Kingscraft& kingscraft_;
        std::shared_ptr<Screen> currentScreen;
        std::function<std::shared_ptr<Screen>()> pending;
        int activeCalls_ = 0;
    };

} // namespace kc::engine
