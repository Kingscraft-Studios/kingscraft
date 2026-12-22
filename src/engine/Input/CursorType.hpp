#pragma once

#include <cstdint>

#include <GLFW/glfw3.h>

namespace kc::engine {

    // Single authoritative cursor code, shared by GLFW, Player and Camera.
    // Disabled hands look/movement to gameplay; every other value is a visible
    // standard cursor shape for menus, overlays and UI.
    enum class CursorType : uint8_t {
        Disabled,
        Arrow,
        Hand,
        IBeam,
        Crosshair,
        ResizeEW,
        ResizeNS,
        ResizeNWSE,
        ResizeNESW,
        ResizeAll,
        NotAllowed,
        Count,
    };

    // GLFW translation of a CursorType, computed once by the inline helper
    // below. shape is only meaningful when mode == GLFW_CURSOR_NORMAL.
    struct CursorSpec {
        int mode = GLFW_CURSOR_NORMAL;
        int shape = GLFW_ARROW_CURSOR;
    };

    inline constexpr CursorSpec toGlfwCursor(CursorType type) noexcept {
        switch (type) {
            case CursorType::Disabled:   return {GLFW_CURSOR_DISABLED, GLFW_ARROW_CURSOR};
            case CursorType::Arrow:      return {GLFW_CURSOR_NORMAL, GLFW_ARROW_CURSOR};
            case CursorType::Hand:       return {GLFW_CURSOR_NORMAL, GLFW_POINTING_HAND_CURSOR};
            case CursorType::IBeam:      return {GLFW_CURSOR_NORMAL, GLFW_IBEAM_CURSOR};
            case CursorType::Crosshair:  return {GLFW_CURSOR_NORMAL, GLFW_CROSSHAIR_CURSOR};
            case CursorType::ResizeEW:   return {GLFW_CURSOR_NORMAL, GLFW_RESIZE_EW_CURSOR};
            case CursorType::ResizeNS:   return {GLFW_CURSOR_NORMAL, GLFW_RESIZE_NS_CURSOR};
            case CursorType::ResizeNWSE: return {GLFW_CURSOR_NORMAL, GLFW_RESIZE_NWSE_CURSOR};
            case CursorType::ResizeNESW: return {GLFW_CURSOR_NORMAL, GLFW_RESIZE_NESW_CURSOR};
            case CursorType::ResizeAll:  return {GLFW_CURSOR_NORMAL, GLFW_RESIZE_ALL_CURSOR};
            case CursorType::NotAllowed: return {GLFW_CURSOR_NORMAL, GLFW_NOT_ALLOWED_CURSOR};
            case CursorType::Count:      break;
        }
        return {GLFW_CURSOR_NORMAL, GLFW_ARROW_CURSOR};
    }

    inline constexpr bool isGameplayCursor(CursorType type) noexcept {
        return type == CursorType::Disabled;
    }

} // namespace kc::engine
