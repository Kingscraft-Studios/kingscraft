#pragma once

#include "engine/Core/Screen/Screen.hpp"
#include "engine/Renderer/World/TerrainRenderer.hpp"
#include "engine/Core/World/World.hpp"
#include "engine/Input/ActionRouter.hpp"
#include "engine/Renderer/UI/Overlay/UiDebugOverlay.hpp"
#include "engine/Renderer/UI/Overlay/UiHotbarOverlay.hpp"
#include "engine/Renderer/UI/Overlay/UiDeathScreenOverlay.hpp"
#include "engine/Renderer/UI/Engine/UiStyleHandle.hpp"
#include "engine/Renderer/UI/Elements/UiRect.hpp"
#include "engine/Event/Core/EventSubscription.hpp"
#include <array>

#include "engine/Event/Listener.hpp"
#include "engine/Event/Events/CursorTypeChangeEvent.hpp"
#include "engine/Event/Events/PlayerDeathEvent.hpp"
#include "engine/Event/Events/PlayerRespawnEvent.hpp"
#include "engine/Event/Events/MetricsUpdateEvent.hpp"
#include "engine/Event/Meta/KCEventHandler.hpp"

namespace kc::engine {

    class WorldScreen : public Screen, public Listener {
    public:
        explicit WorldScreen(Kingscraft& kingscraft);

        void init() override;
        void tick(double dt) override;
        void render(FrameScene& scene) override;
        void cleanup() override;
        void onMouseButton(int button, int action, int mods) override;
        void onScroll(double dx, double dy) override;

        KC_EVENT_HANDLER(CursorTypeChangeEvent, onCursorTypeChange, ThreadName::GameLogic)
        KC_EVENT_HANDLER(PlayerDeathEvent, onPlayerDeath, ThreadName::GameLogic)
        KC_EVENT_HANDLER(PlayerRespawnEvent, onPlayerRespawn, ThreadName::GameLogic)
        KC_EVENT_HANDLER(MetricsUpdateEvent, onMetricsUpdate, ThreadName::GameLogic)
    private:
        void onCursorTypeChange(CursorTypeChangeEvent& event);
        void onPlayerDeath(PlayerDeathEvent& event);
        void onPlayerRespawn(PlayerRespawnEvent& event);
        void onMetricsUpdate(MetricsUpdateEvent& event);

        // Recomputes the desired cursor from debug / death state and goes
        // through the single Kingscraft::setCursorType entry point.
        void refreshCursor();

        VkExtent2D extent_{};

        bool pauseRequested_ = false;

        // RAII bindings: removing the world context drops Esc/hotbar bindings.
        ContextHandle worldContext_;
        ActionRouter::Subscription pauseSub_;
        std::array<ActionRouter::Subscription, HOTBAR_SLOT_COUNT> hotbarSubs_;

        TerrainRenderer terrainRenderer_;
        UiDebugOverlay debugOverlay_;
        // Registers this screen instance as the listener; auto-unregisters on destroy.
        EventSubscription worldEventsSub_;
        UiHotbarOverlay hotbar_;
        UiDeathScreenOverlay deathScreen_;
        UiRect crosshairH_;
        UiRect crosshairV_;
        UiStyleHandle crosshairStyle_;
    };

} // namespace kc::engine
