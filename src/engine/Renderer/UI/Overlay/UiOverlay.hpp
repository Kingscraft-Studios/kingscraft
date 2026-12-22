#pragma once

namespace kc::engine {

    class UiWrapper;

    // Screen-attached overlay. The owning screen drives the lifecycle and adds
    // its elements to the shared UiWrapper. Registered elements are resized by
    // UiWrapper alongside screen-owned elements, including stacked overlays.
    class UiOverlay {
    public:
        virtual ~UiOverlay() = default;

        virtual void init(UiWrapper& ui, float screenW, float screenH) = 0;
        virtual void cleanup(UiWrapper& ui) = 0;

        virtual void tick(UiWrapper& ui, double dt) {}
        virtual void render(UiWrapper& ui, double dt) {}

        // Raw key/char switch — delegates to UiWrapper.
        void setRawKeyCharEnabled(UiWrapper& ui, bool enabled);
        void enableRawKeyChar(UiWrapper& ui);
        void disableRawKeyChar(UiWrapper& ui);
    };

} // namespace kc::engine
