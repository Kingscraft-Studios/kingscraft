#pragma once

#include <cstdint>
#include <glm/glm.hpp>

namespace kc::engine {

    // Single Vulkan API version targeted by the engine (Vulkan, VMA, shaderc).
    // Kept as macros so VMA's preprocessor checks can derive its own version
    // format (major * 1'000'000 + minor * 1'000) from the same source.
    #define KC_VULKAN_VERSION_MAJOR 1
    #define KC_VULKAN_VERSION_MINOR 2

    // Matches VK_MAKE_API_VERSION(0, MAJOR, MINOR, 0) without pulling vulkan.h
    // into every non-renderer TU that includes Constants.hpp. Verified against
    // VK_MAKE_API_VERSION in Device.cpp.
    constexpr uint32_t VULKAN_API_VERSION = (static_cast<uint32_t>(KC_VULKAN_VERSION_MAJOR) << 22U) | (static_cast<uint32_t>(KC_VULKAN_VERSION_MINOR) << 12U);

    // Engine identity shown in the startup banner and logs. The version itself
    // lives in common::Versions.
    constexpr const char* ENGINE_NAME = "Kingscraft Engine";

    // Wayland app_id. Must match the launcher's installed desktop-entry ID so the
    // compositor applies that entry's Icon= to our window. GLFW cannot set a window
    // icon directly on Wayland; on other platforms this hint is ignored.
    constexpr const char* WAYLAND_APP_ID = "net.kingscraft.Launcher";

    // Some Misc Constants
    // Two CPU frame contexts with the swapchain's usual three images is the
    // sweet spot here. Three CPU frames in flight over-queues immediate present,
    // inflates fence waits, and makes GPU timestamps include image-available wait.
    // RenderEngine still waits per-image fences before reusing a command buffer.
    constexpr int MAX_FRAMES_IN_FLIGHT = 2;
    constexpr int DEFAULT_WINDOW_WIDTH = 900;
    constexpr int DEFAULT_WINDOW_HEIGHT = 650;

    // Noesis Buton Names
    constexpr const char* BTN_ENTER_WORLD = "EnterWorldButton";
    constexpr const char* BTN_QUIT_GAME   = "QuitButton";
    constexpr const char* BTN_RESPAWN     = "RespawnButton";

    // Color palette (main menu)
    constexpr glm::vec4 GOLD{0.831f, 0.686f, 0.216f, 1.0f};         // #D4AF37
    constexpr glm::vec4 GOLD_DARK{0.749f, 0.643f, 0.447f, 1.0f};    // #BFA472
    constexpr glm::vec4 BG_PURPLE{0.188f, 0.039f, 0.322f, 1.0f};    // #300A52
    constexpr glm::vec4 BG_DARK{0.020f, 0.008f, 0.031f, 1.0f};      // #050208
    constexpr glm::vec4 TRANSPARENT{0.0f, 0.0f, 0.0f, 0.0f};

    // Death screen palette
    constexpr glm::vec4 DEATH_TINT{0.55f, 0.02f, 0.02f, 0.40f};
    constexpr glm::vec4 DEATH_RED{0.85f, 0.12f, 0.12f, 1.0f};
    constexpr glm::vec4 BLOOD_DARK{0.35f, 0.02f, 0.02f, 1.0f};
    constexpr glm::vec4 BLOOD_DARK_TRANSP{0.35f, 0.02f, 0.02f, 0.85f};

} // namespace kc::engine
