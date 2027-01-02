#pragma once

#include "engine/Core/Screen/Screen.hpp"
#include <functional>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>

#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

    class Kingscraft;

    class ScreenManager {
    public:
        struct AfterActivation {
            std::function<void()> callback;
        };

        explicit ScreenManager(Kingscraft& kingscraft) : kingscraft_(kingscraft) {}
        ~ScreenManager() { cleanup(); }

        static AfterActivation afterActivation(std::function<void()> callback) {
            return {std::move(callback)};
        }

        // Single screen-transition entry point. When called from outside any
        // active screen method, the current screen is destroyed and the new one
        // is installed immediately. When called from inside a screen callback,
        // the switch is queued and applied once that callback returns, so a
        // screen is never destroyed while its own method is on the stack.
        template<typename T, typename... Args>
        void setScreen(Args&&... args) {
            request<T>({}, std::forward<Args>(args)...);
        }

        template<typename T, typename... Args>
        void setScreen(AfterActivation completion, Args&&... args) {
            request<T>(std::move(completion.callback), std::forward<Args>(args)...);
        }

        Screen* getCurrent() { return currentScreen.get(); }

        template<typename T>
        SharedPtr<T> getCurrentShared() const {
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
            pending.reset();
            destroyCurrent();
        }
        bool hasScreen() const { return currentScreen != nullptr; }

    private:
        struct ActiveScreenScope {
            ScreenManager& manager;
            explicit ActiveScreenScope(ScreenManager& m) : manager(m) { ++manager.activeCalls_; }
            ~ActiveScreenScope() { --manager.activeCalls_; }
        };

        struct PendingTransition {
            std::function<SharedPtr<Screen>()> factory;
            std::function<void()> afterActivation;
        };

        template<typename T, typename... Args>
        void request(std::function<void()> completion, Args&&... args) {
            if (activeCalls_ > 0) {
                queue<T>(std::move(completion), std::forward<Args>(args)...);
                return;
            }
            activate<T>(std::move(completion), std::forward<Args>(args)...);
        }

        template<typename T, typename... Args>
        void queue(std::function<void()> completion, Args&&... args) {
            // tuple<Args...> preserves lvalue references and stores by value
            // otherwise. Kingscraft& is injected by ScreenManager, not by callers.
            auto stored = std::tuple<Args...>(std::forward<Args>(args)...);
            pending = PendingTransition{
                [this, stored = std::move(stored)]() mutable -> SharedPtr<Screen> {
                    return std::apply([this](auto&&... unpacked) -> SharedPtr<Screen> {
                        return MakeSharedPtr<T>(
                                kingscraft_, std::forward<decltype(unpacked)>(unpacked)...);
                    }, std::move(stored));
                },
                std::move(completion),
            };
        }

        template<typename T, typename... Args>
        void activate(std::function<void()> completion, Args&&... args) {
            auto nextScreen = MakeSharedPtr<T>(kingscraft_, std::forward<Args>(args)...);
            destroyCurrent();
            currentScreen = std::move(nextScreen);
            {
                ActiveScreenScope scope(*this);
                currentScreen->init();
            }
            if (completion) completion();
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
            auto transition = std::move(*pending);
            pending.reset();
            auto nextScreen = transition.factory();
            destroyCurrent();
            currentScreen = std::move(nextScreen);
            if (!currentScreen) return;
            {
                ActiveScreenScope scope(*this);
                currentScreen->init();
            }
            if (transition.afterActivation) transition.afterActivation();
        }

        Kingscraft& kingscraft_;
        SharedPtr<Screen> currentScreen;
        std::optional<PendingTransition> pending;
        int activeCalls_ = 0;
    };

} // namespace kc::engine
