#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>

#include <GLFW/glfw3.h>

#include "engine/Input/Action.hpp"
#include "engine/Input/BindingRegistry.hpp"
#include "engine/Input/CursorType.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

    // The authoritative cursor state: type plus a generation bumped each time
    // InputThread applies a new cursor. GameLogic uses the generation to resync
    // its mouse-delta baseline across the asynchronous GLFW mode change.
    struct CursorState {
        CursorType type = CursorType::Disabled;
        uint32_t generation = 0;
    };

    // Input-thread-owned binding evaluator.
    //
    // Owned by InputThread. GameLogic interacts with it only through:
    //   * getRegistry()/addContext() (BindingRegistry is mutex-protected), and
    //   * isActionDown() / getCursorState() (atomic).
    // Action press/release events are posted to the GameLogic mailbox as POD
    // ActionEvent values and dispatched by ActionRouter there.
    class InputSystem {
    public:
        explicit InputSystem(SharedPtr<BindingRegistry> registry);

        // --- Input thread only ------------------------------------------
        void onKey(int key, int scancode, int action, int mods);
        void onChar(unsigned int codepoint);
        void update();
        void setCursorType(CursorType type);

        // --- Any thread (atomic) ----------------------------------------
        bool isActionDown(Action action) const;
        CursorState getCursorState() const;

        SharedPtr<BindingRegistry> getRegistry() const { return registry_; }

    private:
        using KeyState = std::array<bool, GLFW_KEY_LAST + 1>;

        static bool chordSatisfied(const Chord& chord, const KeyState& keys);
        static bool isSuppressed(const BindingTable& table, std::size_t index,
                                 const KeyState& keys);
        void emit(const ActionEvent& event);

        SharedPtr<BindingRegistry> registry_;

        KeyState keyDown_{};
        std::array<bool, ACTION_COUNT> prevSatisfied_{};
        // Whether the action had any binding in the previous update. Used to
        // suppress the synthetic Pressed edge when a context is added while
        // the chord is already held (e.g. holding Space during world load).
        std::array<bool, ACTION_COUNT> hadBinding_{};
        std::array<std::atomic<bool>, ACTION_COUNT> actionDown_{};
        // Packed CursorState: low 8 bits CursorType, upper 24 bits generation.
        std::atomic<uint32_t> cursorState_{static_cast<uint8_t>(CursorType::Disabled)};

        static uint32_t packCursorState(CursorType type, uint32_t generation) noexcept {
            return (generation << 8) | static_cast<uint32_t>(static_cast<uint8_t>(type));
        }
    };

} // namespace kc::engine
