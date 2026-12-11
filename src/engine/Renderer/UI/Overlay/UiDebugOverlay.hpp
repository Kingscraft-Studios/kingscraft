#pragma once

#include "engine/Renderer/UI/Overlay/UiOverlay.hpp"
#include "engine/Renderer/UI/Engine/UiStyleHandle.hpp"
#include "engine/Renderer/UI/Elements/UiTextBlock.hpp"
#include "engine/Renderer/UI/Elements/UiGroup.hpp"
#include "engine/Util/TimeUtil.hpp"
#include "engine/Core/Observability/Metrics/MetricsTypes.hpp"
#include "engine/Event/Events/MetricsUpdateEvent.hpp"
#include "engine/Event/KCEventHandler.hpp"
#include "engine/Event/Listener.hpp"
#include "engine/Event/detail/EventRegistrar.hpp"

#include <atomic>
#include <memory>

namespace kc::engine {

    class UiWrapper;

    class UiDebugOverlay : public UiOverlay, public Listener {
    public:
        void init(UiWrapper& ui, float screenW, float screenH) override;
        void update(UiWrapper& ui);
        void setFrame(const FrameMetrics& frame);
        void cleanup(UiWrapper& ui) override;

        // Must be public: EventManager's generated dispatch lambda calls the
        // kcOnEvent helper from outside the class. Runs on the renderer thread
        // (the event is posted there by Observability).
        KC_EVENT_HANDLER(MetricsUpdateEvent, onMetricsUpdate, ThreadName::Renderer)

    private:
        void onMetricsUpdate(MetricsUpdateEvent& event);

        // Flipped false in cleanup() BEFORE the elements are detached, so an
        // event already queued to the renderer thread becomes a no-op instead of
        // touching a torn-down overlay.
        std::atomic<bool> active_{false};
        UiWrapper* ui_ = nullptr;

        UiGroup group_;
        UiTextBlock line1_;
        UiTextBlock line2_;
        UiTextBlock line3_;
        UiTextBlock line4_;
        UiStyleHandle style_;
        double lastTime_ = 0.0;
        double elapsed_ = 0.0;
        int frameCount_ = 0;
        uint64_t latestFrames_ = 0;
        uint64_t prevFrames_ = 0;
        double latestCIdle_ = 0.0;

        double latestCpuMs_ = 0.0;
        double latestGpuMs_ = 0.0;
        double latestWorldGpuMs_ = 0.0;
        double latestUiGpuMs_ = 0.0;
        double latestCpuTickMs_ = 0.0;
        double latestCpuSubmitMs_ = 0.0;
        double latestCmdRecordMs_ = 0.0;
        double latestFrustumMs_ = 0.0;
        double latestDrawMs_ = 0.0;
        double latestMemBwGBs_ = 0.0;
        double latestOverdraw_ = 0.0;
        uint64_t latestIaVerts_ = 0;
        uint64_t latestIaPrims_ = 0;
        uint64_t latestVsInvoc_ = 0;
        uint64_t latestFsInvoc_ = 0;
        uint64_t latestClipPrims_ = 0;
        uint32_t latestVisibleChunks_ = 0;
        uint32_t latestVisibleSubChunks_ = 0;
        uint32_t latestOcclusionTested_ = 0;
        uint32_t latestOcclusionRemoved_ = 0;
    };

} // namespace kc::engine
