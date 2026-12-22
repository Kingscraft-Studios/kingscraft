#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "engine/Core/Threading/Threads/GenericThread.hpp"
#include "engine/Bus/Mailbox.hpp"
#include "engine/Core/Config/Constants.hpp"
#include "engine/Util/WindowUtil.hpp"
#include "engine/Input/BindingRegistry.hpp"
#include "engine/Input/InputSystem.hpp"
#include "engine/Renderer/Frame/GLFWWindow.hpp"

namespace kc::engine {
    class InputThread : public GenericThread{
    public:

        void start() override;
        void run() override;
        void signalQuit() override;
        void stop() override;

        bool shouldClose() const {
            return closeRequested_.load(std::memory_order_acquire);
        }
        WindowExtent getExtent() {
            return {cachedWidth_.load(std::memory_order_acquire),
                    cachedHeight_.load(std::memory_order_acquire)};
        }
        bool wasWindowResized() {
            return windowResized_.load(std::memory_order_acquire);
        }
        // Called by Renderer between frames (Renderer thread). It only
        // touches the atomic flag: GLFWWindow::framebufferResized is written by
        // the input thread's resize callback and must not be mutated from here.
        void resetWindowResizedFlag() {
            windowResized_.store(false, std::memory_order_release);
        }
        void toggleFullscreen() {
            window->toggleFullscreen();
        }
        double getLastX() const {
            return lastMouseX_.load(std::memory_order_acquire);
        }
        double getLastY() const {
            return lastMouseY_.load(std::memory_order_acquire);
        }
        void setWindowClose() {
            window->setWindowClose();
            closeRequested_.store(true, std::memory_order_release);
        }
        void setCursorType(CursorType type, CursorSpec spec) {
            window->setCursorType(type, spec);
            inputSystem_->setCursorType(type);
        }
        void setIcon(unsigned char* pixels, int width, int height) {
            window->setIcon(pixels, width, height);
        }

        using MouseMovementCallback = GLFWWindow::MouseMovementCallback;
        using MouseButtonCallback = GLFWWindow::MouseButtonCallback;
        using ScrollCallback = GLFWWindow::ScrollCallback;
        using KeyCallback = GLFWWindow::KeyCallback;
        using CharCallback = GLFWWindow::CharCallback;

        void setMouseMoveCallback(MouseMovementCallback cb) {
            window->setMouseMoveCallback(std::move(cb));
        }
        void setMouseButtonCallback(MouseButtonCallback cb) {
            window->setMouseButtonCallback(std::move(cb));
        }
        void setScrollCallback(ScrollCallback cb) {
            window->setScrollCallback(std::move(cb));
        }
        void setKeyCallback(KeyCallback cb) {
            window->setKeyCallback(std::move(cb));
        }
        void setCharCallback(CharCallback cb) {
            window->setCharCallback(std::move(cb));
        }
        void setFullscreenToggleCallback(std::function<void()> callback) {
            window->setFullscreenToggleCallback(std::move(callback));
        }
        // Called by Device on the Renderer thread: GLFW surfaces can be created
        // from a different thread than the window owner.
        void createSurface(VkInstance instance, VkSurfaceKHR& surface) {
            window->createWindowSurface(instance, &surface);
        }
        bool isInitialized() {
            return initialized.load(std::memory_order_acquire);
        }
        void setClipBoard(const std::string text) {
            window->setClipboard(text.c_str());
        }
        // Called by Renderer while minimizing (Renderer thread) so the
        // renderer can block until the window is restored.
        void waitEvents() {
            window->waitEvents();
        }

        // Shared registry: GameLogic registers contexts through ActionRouter,
        // the input thread evaluates them through InputSystem.
        InputSystem& getInputSystem() {
            return *inputSystem_;
        }

    private:
        WindowCreateInfo info{DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT, "Kingscraft"};
        std::unique_ptr<GLFWWindow> window = std::make_unique<GLFWWindow>(info.width, info.height, info.name);

        // registry_ must be declared before inputSystem_ (it seeds it).
        std::shared_ptr<BindingRegistry> registry_ = std::make_shared<BindingRegistry>();
        std::unique_ptr<InputSystem> inputSystem_ = std::make_unique<InputSystem>(registry_);

        std::shared_ptr<Mailbox> mailbox;
        std::atomic<bool> running;
        std::atomic<bool> initialized{false};
        std::atomic<bool> closeRequested_{false};
        std::atomic<bool> windowResized_{false};

        std::atomic<uint32_t> cachedWidth_{window->getExtent().width};
        std::atomic<uint32_t> cachedHeight_{window->getExtent().height};
        std::atomic<double> lastMouseX_{window->getLastX()};
        std::atomic<double> lastMouseY_{window->getLastY()};
    };
}