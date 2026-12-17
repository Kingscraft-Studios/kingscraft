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
#include "../../Event/Core/EventSubscription.hpp"
#include <array>
#include <memory>
#include <glm/glm.hpp>

namespace kc::engine {

    class Item;

    class WorldScreen : public Screen {
    public:
        explicit WorldScreen();
        ~WorldScreen() override;

        void init() override;
        void tick(double dt) override;
        void render(FrameScene& scene) override;
        void cleanup() override;
        void onMouseButton(int button, int action, int mods) override;
        void onScroll(double dx, double dy) override;

        // GameLogic-facing stack operations; forwarded to the hotbar under UiGuard.
        bool canAcceptItem(const Item& item) const;
        void addItemToHotbar(const Item& item, int count = 1);
        bool consumeSelectedItem(int count = 1);

        // Driven by PlayerLifecycleListener when the player dies/respawns;
        // owns the cursor + UI-layer + death-overlay transition (GameLogic thread).
        void onPlayerDeath();
        void onPlayerRespawn();
    private:
        // Creates/removes the raw-text UI capture context. Capture is active
        // while either reason is set (debug UI or death screen); the cursor is
        // normal while UI text is captured and disabled otherwise. The reasons
        // are tracked separately so respawning cannot cancel debug capture.
        void updateUiCapture();
        bool debugCapture_ = false;
        bool deathCapture_ = false;

        VkExtent2D extent_{};

        bool cleanedUp_ = false;
        bool pauseRequested_ = false;

        // RAII bindings: removing the world context drops Esc/hotbar bindings,
        // and the UI capture context replaces the old BindLayer::UI toggle.
        ContextHandle worldContext_;
        ContextHandle uiContext_;
        ActionRouter::Subscription pauseSub_;
        std::array<ActionRouter::Subscription, HOTBAR_SLOT_COUNT> hotbarSubs_;

        TerrainRenderer terrainRenderer_;
        // Shared: the MetricsUpdateEvent listener keeps it alive while an event
        // is in flight to the renderer thread, even after this screen is torn
        // down (cleanup() flips it inactive so late events are no-ops).
        std::shared_ptr<UiDebugOverlay> debugOverlay_;
        EventSubscription debugOverlaySub_;
        // Mirrored into FrameScene::profilingQueriesEnabled each render pass so
        // the renderer knows the GPU/pipeline stats have a live consumer.
        bool debugOverlayActive_ = false;
        bool wasDebugOn_ = false;
        UiHotbarOverlay hotbar_;
        UiDeathScreenOverlay deathScreen_;
        UiRect crosshairH_;
        UiRect crosshairV_;
        UiStyleHandle crosshairStyle_;
    };

} // namespace kc::engine
