#include "engine/Renderer/UI/Overlay/UiDebugOverlay.hpp"
#include "engine/Util/StringUtils.hpp"
#include "engine/Renderer/UI/UiWrapper.hpp"
#include "engine/Renderer/UI/Engine/UiStyle.hpp"
#include "engine/Threads/Engine.hpp"
#include "engine/Threads/Kingscraft.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Registry/Registry.hpp"

namespace kc::engine {

    void UiDebugOverlay::init(UiWrapper& ui, float screenW, float screenH) {
        (void)screenW;
        (void)screenH;

        style_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Font,
            .color1 = {1.0f, 1.0f, 1.0f, 1.0f}
        });

        line1_.setAnchor({0.0f, 0.0f}, {10.0f, 10.0f});
        line1_.setNormalizedSize({0.65f, 0.04f});
        line1_.setFontSize(24.0f);
        line1_.setText("FPS: --  Frame: --  GPU: --  [W:--  UI:--]");
        line1_.setFont("default");
        line1_.setColor({1.0f, 1.0f, 1.0f, 1.0f});
        line1_.setStyleIndex(style_.index());
        line1_.setName("DebugLine1");
        group_.add(&line1_);

        line2_.setAnchor({0.0f, 0.03f}, {10.0f, 10.0f});
        line2_.setNormalizedSize({0.65f, 0.035f});
        line2_.setFontSize(18.0f);
        line2_.setText("Verts: --  Tris: --  Ch: --  FS: --  OD: --  BW: --");
        line2_.setFont("default");
        line2_.setColor({0.6f, 1.0f, 0.6f, 1.0f});
        line2_.setStyleIndex(style_.index());
        line2_.setName("DebugLine2");
        group_.add(&line2_);

        line3_.setAnchor({0.0f, 0.055f}, {10.0f, 10.0f});
        line3_.setNormalizedSize({0.65f, 0.035f});
        line3_.setFontSize(18.0f);
        line3_.setText("CPU: --  [Cmd:--  Draw:--  Sub:--]  Idle:--  Clip:--");
        line3_.setFont("default");
        line3_.setColor({0.7f, 0.7f, 1.0f, 1.0f});
        line3_.setStyleIndex(style_.index());
        line3_.setName("DebugLine3");
        group_.add(&line3_);

        line4_.setAnchor({0.0f, 0.08f}, {10.0f, 10.0f});
        line4_.setNormalizedSize({0.65f, 0.035f});
        line4_.setFontSize(18.0f);
        line4_.setText("Biome: --");
        line4_.setFont("default");
        line4_.setColor({0.6f, 1.0f, 1.0f, 1.0f});
        line4_.setStyleIndex(style_.index());
        line4_.setName("DebugLine4");
        group_.add(&line4_);

        group_.addToWrapper(ui);

        lastTime_ = TimeUtil::uptimeSeconds();

        // Metrics arrive via MetricsUpdateEvent (posted to the renderer thread
        // by Observability). The listener is registered by the owning screen with
        // a scoped subscription, so it detaches on teardown.
        ui_ = &ui;
        active_.store(true, std::memory_order_release);
    }

    void UiDebugOverlay::onMetricsUpdate(MetricsUpdateEvent& event) {
        if (!active_.load(std::memory_order_acquire)) return;
        setFrame(event.getMetrics());
        if (ui_) update(*ui_);
    }

    void UiDebugOverlay::update(UiWrapper& ui) {
        UiGuard guard(ui);
        double now = TimeUtil::uptimeSeconds();
        double dt = now - lastTime_;
        lastTime_ = now;

        elapsed_ += dt;
        frameCount_ += (latestFrames_ > prevFrames_) ? static_cast<int>(latestFrames_ - prevFrames_) : 0;
        prevFrames_ = latestFrames_;

        if (elapsed_ >= 0.25) {
            float fps = (frameCount_ > 0) ? frameCount_ / static_cast<float>(elapsed_) : 0.0f;
            float ms = (frameCount_ > 0) ? (elapsed_ / static_cast<double>(frameCount_)) * 1000.0f : 0.0f;

            char buf[256];
            int n = snprintf(buf, sizeof(buf),
                "FPS: %.0f  Frame: %.1fms  GPU: %.1fms  [W:%.1f  UI:%.1f]",
                fps, ms, latestGpuMs_,
                latestWorldGpuMs_, latestUiGpuMs_);
            line1_.setText(std::string(buf, n));

            uint64_t fsMil = latestFsInvoc_ / 1000000;
            char buf2[256];
            int n2 = snprintf(buf2, sizeof(buf2),
                "Verts: %llu  Tris: %llu  Ch: %u/%u  FS: %lluM  OD: %.1fx  BW: %.1fGB/s",
                (unsigned long long)latestIaVerts_,
                (unsigned long long)latestIaPrims_,
                latestVisibleSubChunks_, latestVisibleChunks_,
                (unsigned long long)fsMil,
                latestOverdraw_, latestMemBwGBs_);
            line2_.setText(std::string(buf2, n2));

            double cpuTotal = latestCpuMs_ + latestCpuTickMs_ + latestCpuSubmitMs_;

            char buf3[256];
            int n3 = snprintf(buf3, sizeof(buf3),
                "CPU:%.1fms [Cmd:%.2f  Draw:%.1f  Sub:%.2f]  CIdle:%.1fms  Occl:%u/%u",
                cpuTotal, latestCmdRecordMs_, latestDrawMs_, latestCpuSubmitMs_,
                latestCIdle_, latestOcclusionRemoved_, latestOcclusionTested_);
            line3_.setText(std::string(buf3, n3));

            // Current biome under the player (published by the GameLogic thread).
            uint64_t enc = Runtime::get().kingscraft->getCurrentBiome();
            std::string biomeName;
            if (enc) biomeName = Registry<Biome>::getRegistry().getIdentifier(enc);
            auto sep = biomeName.find(':');
            if (sep != std::string::npos) biomeName = biomeName.substr(sep + 1);
            if (biomeName.empty()) biomeName = "--";
            std::string line4 = StringUtils::build("Biome: {}{}", biomeName,
                Runtime::get().kingscraft->isPlayerFlying() ? "  [FLY]" : "");
            line4_.setText(line4);

            elapsed_ = 0.0;
            frameCount_ = 0;
        }
    }

    void UiDebugOverlay::setFrame(const FrameMetrics& frame) {
        latestCpuMs_ = frame.gpu.cpuFrameMs;
        latestGpuMs_ = frame.gpu.gpuFrameMs;
        latestWorldGpuMs_ = frame.gpu.worldGpuMs;
        latestUiGpuMs_ = frame.gpu.uiGpuMs;
        latestCpuTickMs_ = frame.cpu.tickMs;
        latestCpuSubmitMs_ = frame.gpu.cpuSubmitMs;
        latestCmdRecordMs_ = frame.gpu.cmdRecordMs;
        latestFrustumMs_ = frame.cpu.frustumMs;
        latestDrawMs_ = frame.cpu.drawMs;
        latestMemBwGBs_ = frame.gpu.memBandwidthGBs;
        latestOverdraw_ = frame.gpu.overdraw;
        latestIaVerts_ = frame.gpu.pipeline.iaVertices;
        latestIaPrims_ = frame.gpu.pipeline.iaPrimitives;
        latestVsInvoc_ = frame.gpu.pipeline.vsInvocations;
        latestFsInvoc_ = frame.gpu.pipeline.fsInvocations;
        latestClipPrims_ = frame.gpu.pipeline.clipPrims;
        latestVisibleChunks_ = frame.cpu.visibleChunks;
        latestVisibleSubChunks_ = frame.cpu.visibleSubChunks;
        latestOcclusionTested_ = frame.cpu.occlusionTested;
        latestOcclusionRemoved_ = frame.cpu.occlusionRemoved;
        latestFrames_ = frame.gpu.frames;
        latestCIdle_ = frame.gpu.cIdle;
    }

    void UiDebugOverlay::cleanup(UiWrapper& ui) {
        // Flip inactive BEFORE detaching the group, so an event already queued
        // to the renderer thread no-ops instead of touching detached elements.
        active_.store(false, std::memory_order_release);
        group_.removeFromWrapper(ui);
    }

} // namespace kc::engine
