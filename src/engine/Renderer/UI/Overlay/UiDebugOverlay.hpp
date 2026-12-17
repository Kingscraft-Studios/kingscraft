#pragma once

#include "engine/Renderer/UI/Overlay/UiOverlay.hpp"
#include "engine/Renderer/UI/Engine/UiStyleHandle.hpp"
#include "engine/Renderer/UI/Elements/UiTextBlock.hpp"
#include "engine/Renderer/UI/Elements/UiGroup.hpp"
#include "engine/Util/TimeUtil.hpp"
#include "engine/Core/Observability/Metrics/MetricsTypes.hpp"
#include "engine/Event/Events/MetricsUpdateEvent.hpp"
#include "../../../Event/Meta/KCEventHandler.hpp"
#include "engine/Event/Listener.hpp"
#include "../../../Event/Meta/EventRegistrar.hpp"

#include <atomic>
#include <cmath>
#include <memory>

#include "engine/Core/Registry/RegistryKey.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/World/Biomes/Biome.hpp"
#include "engine/Threads/Kingscraft.hpp"

namespace kc::engine {

    class UiWrapper;

    class UiDebugOverlay : public UiOverlay, public Listener {
    public:
        void init(UiWrapper& ui, float screenW, float screenH) override;
        void update(UiWrapper& ui);
        void setFrame(const FrameMetrics& frame);
        void cleanup(UiWrapper& ui) override;

        KC_EVENT_HANDLER(MetricsUpdateEvent, onMetricsUpdate, ThreadName::GameLogic)

    private:
        std::string getBiomeName() {
            if (World* world = Runtime::get().kingscraft->getWorldManager().getWorld()) {
                const glm::vec3 body = world->getPlayer().getBodyPosition();

                if (const auto* terrainGenerator = dynamic_cast<const DefaultTerrainGenerator*>(&world->getTerrainGenerator())) {
                    // getBiomeAt() returns a RegistryKey by value; resolve it into a
                    // guarded Biome* instead of binding a reference to the temporary.
                    const RegistryKey<Biome> key = terrainGenerator->getBiomeAt(
                        static_cast<int>(std::floor(body.x)),
                        static_cast<int>(std::floor(body.z)));

                    if (const Biome* biome = key) {
                        const std::string& name = biome->getName();
                        if (!name.empty()) {
                            return name;
                        }
                    }
                }
            }

            return "--";
        }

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
