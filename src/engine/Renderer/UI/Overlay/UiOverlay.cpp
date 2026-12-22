#include "engine/Renderer/UI/Overlay/UiOverlay.hpp"
#include "engine/Renderer/UI/UiWrapper.hpp"

namespace kc::engine {

    void UiOverlay::setRawKeyCharEnabled(UiWrapper& ui, bool enabled) {
        ui.setRawKeyCharEnabled(enabled);
    }

    void UiOverlay::enableRawKeyChar(UiWrapper& ui) {
        setRawKeyCharEnabled(ui, true);
    }

    void UiOverlay::disableRawKeyChar(UiWrapper& ui) {
        setRawKeyCharEnabled(ui, false);
    }

} // namespace kc::engine
