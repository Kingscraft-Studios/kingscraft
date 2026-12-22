#include "engine/Renderer/Frame/GLFWWindow.hpp"

#include "engine/Core/Config/Constants.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"
#include "common/Platform/CursorTheme.hpp"

#include <stdexcept>
#include <string>

namespace kc::engine {

    GLFWWindow::GLFWWindow(int w, int h, const std::string& name) : width{w}, height{h}, windowName{name} {
        initWindow();
    }

    GLFWWindow::~GLFWWindow() {
        for (GLFWcursor* cursor : standardCursors_) {
            if (cursor) glfwDestroyCursor(cursor);
        }
        glfwDestroyWindow(window);
        glfwTerminate();
    }

    void GLFWWindow::setCursorType(CursorType type, CursorSpec spec) {
        glfwSetInputMode(window, GLFW_CURSOR, spec.mode);
        if (spec.mode != GLFW_CURSOR_NORMAL) {
            glfwSetCursor(window, nullptr);
            return;
        }

        const std::size_t index = static_cast<std::size_t>(type);
        if (index >= standardCursors_.size()) return;

        if (!standardCursors_[index]) {
            standardCursors_[index] = glfwCreateStandardCursor(spec.shape);
        }
        // Explicit standard cursors let GLFW resolve the active platform theme.
        glfwSetCursor(window, standardCursors_[index]);
    }

    void GLFWWindow::initWindow() {
        glfwSetErrorCallback([](int error, const char* description) {
            LogUtils::error(ThreadName::Input, "GLFW",
                StringUtils::build("GLFW error {}: {}", error,
                                   description ? description : "unknown"));
        });

        const common::platform::CursorThemeSettings cursorThemeSettings =
            common::platform::initializeCursorTheme();
        if (!glfwInit()) throw std::runtime_error("Failed to initialize GLFW");

        const int platform = glfwGetPlatform();
        const char* platformName = platform == GLFW_PLATFORM_WAYLAND ? "Wayland" :
                                   platform == GLFW_PLATFORM_X11 ? "X11" :
                                   platform == GLFW_PLATFORM_WIN32 ? "Win32" : "other";
        LogUtils::info(ThreadName::Input, "GLFW",
            StringUtils::build("Platform: {}, cursor theme: {}, size: {}{}", platformName,
                               cursorThemeSettings.theme, cursorThemeSettings.size,
                               cursorThemeSettings.source.empty() ? "" :
                                   StringUtils::build(" ({})", cursorThemeSettings.source)));

        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
        glfwWindowHintString(GLFW_WAYLAND_APP_ID, WAYLAND_APP_ID);

        window = glfwCreateWindow(width, height, windowName.c_str(), nullptr, nullptr);

        glfwGetWindowPos(window, &windowedX, &windowedY);
        glfwGetWindowSize(window, &windowedWidth, &windowedHeight);

        monitor = glfwGetPrimaryMonitor();
        videoMode = glfwGetVideoMode(monitor);


        glfwSetWindowUserPointer(window, this);

        glfwSetCursorPosCallback(window, [](GLFWwindow* w, double xpos, double ypos) {
        auto win = static_cast<GLFWWindow*>(glfwGetWindowUserPointer(w));
        if (win) {
            win->lastX = xpos;
            win->lastY = ypos;
            if (win->mousePosHook_) win->mousePosHook_(xpos, ypos);

            if (win->mouseMovementCallback) {
                win->mouseMovementCallback(xpos, ypos);
            }
        }
    });

        glfwSetMouseButtonCallback(window, [](GLFWwindow* w, int button, int action, int mods) {
        auto kcWin = static_cast<GLFWWindow*>(glfwGetWindowUserPointer(w));
        if (kcWin && kcWin->mouseButtonCallback) {
            kcWin->mouseButtonCallback(button, action, mods);
        }
    });

        glfwSetScrollCallback(window, [](GLFWwindow* w, double xoffset, double yoffset) {
            auto win = static_cast<GLFWWindow*>(glfwGetWindowUserPointer(w));
            if (win && win->scrollCallback)
                win->scrollCallback(xoffset, yoffset);
        });

        glfwSetKeyCallback(window, [](GLFWwindow* w, int key, int scancode, int action, int mods) {
            auto win = static_cast<GLFWWindow*>(glfwGetWindowUserPointer(w));
            if (win && win->keyCallback) {
                win->keyCallback(key, scancode, action, mods);
            }
        });

        glfwSetCharCallback(window, [](GLFWwindow* w, unsigned int codepoint) {
            auto win = static_cast<GLFWWindow*>(glfwGetWindowUserPointer(w));
            if (win && win->charCallback) {
                win->charCallback(codepoint);
            }
        });

        glfwSetFramebufferSizeCallback(window, framebufferResizeCallback);
    }

    void GLFWWindow::createWindowSurface(VkInstance instance, VkSurfaceKHR *surface) {
        if (glfwCreateWindowSurface(instance, window, nullptr, surface) != VK_SUCCESS) {
            throw std::runtime_error("failed to create window surface!");
        }
    }

    void GLFWWindow::framebufferResizeCallback(GLFWwindow* window, int width, int height) {
        auto kcWindow = static_cast<GLFWWindow*>(glfwGetWindowUserPointer(window));
        if (!kcWindow) return;

        kcWindow->framebufferResized = true;
        kcWindow->width = width;
        kcWindow->height = height;
        if (kcWindow->resizeHook_) kcWindow->resizeHook_(width, height);
    }

    void GLFWWindow::toggleFullscreen() {
        if (!isFullscreen) {
            // Save the current window position and size
            glfwGetWindowPos(window, &windowedX, &windowedY);
            glfwGetWindowSize(window, &windowedWidth, &windowedHeight);

            // Switch to fullscreen on the primary monitor
            glfwSetWindowMonitor(window, monitor, 0, 0, videoMode->width, videoMode->height, videoMode->refreshRate);
            isFullscreen = true;
        } else {
            // Restore to windowed mode
            glfwSetWindowMonitor(window, nullptr, windowedX, windowedY, windowedWidth, windowedHeight, 0);
            isFullscreen = false;
        }
    }

    void GLFWWindow::setIcon(unsigned char* pixels, int width, int height) {
        if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) return; // Skip if Platform is Wayland

        GLFWimage icon[1];
        icon[0].width = width;
        icon[0].height = height;
        icon[0].pixels = pixels;
        glfwSetWindowIcon(window, 1, icon);
    }

}  // namespace kc::engine