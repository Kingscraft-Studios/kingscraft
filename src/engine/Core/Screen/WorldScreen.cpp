#include "engine/Core/Screen/WorldScreen.hpp"

#include <utility>
#include <vector>

#include "engine/Core/World/World.hpp"
#include "engine/Event/Core/EventManager.hpp"
#include "engine/Event/Events/BlockBreakEvent.hpp"
#include "engine/Event/Events/BlockPlaceEvent.hpp"
#include "engine/Renderer/UI/Debug/ProfilingCapture.hpp"
#include "engine/Renderer/UI/UiWrapper.hpp"
#include "engine/Renderer/UI/Engine/UiStyle.hpp"
#include "engine/Core/Config/RendererSettings.hpp"
#include "engine/Core/Config/Constants.hpp"
#include "engine/Input/Keys.hpp"
#include "engine/Core/World/Physics/Raycast.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/Items/BlockItem.hpp"
#include "engine/Core/Screen/MainMenuScreen.hpp"
#include "engine/Core/Threading/Threads/Kingscraft.hpp"
#include "engine/Core/Threading/Threads/InputThread.hpp"
#include "engine/Core/Threading/Threads/RenderThread.hpp"
#include "engine/Core/Threading/Threads/Engine.hpp"
#include "engine/Util/LogUtils.hpp"

namespace kc::engine {

    namespace {
        const Chunk* worldChunkLookup(int gx, int gz, void* ctx) {
            return static_cast<const World*>(ctx)->getChunk(gx, gz);
        }

        uint64_t worldChunkOcclusionGen(int gx, int gz, void* ctx) {
            return static_cast<const World*>(ctx)->getChunkOcclusionGen(gx, gz);
        }
    }

    WorldScreen::WorldScreen() {
        extent_ = Runtime::get().renderThread->getRenderer().getExtent();
    }

    void WorldScreen::init() {
        auto& ui = Runtime::get().renderThread->getUI();

        refreshCursor();

        debugOverlay_.init(ui, static_cast<float>(extent_.width), static_cast<float>(extent_.height));

        // Register this existing WorldScreen instance (no new object).
        worldEventsSub_ = EventManager::get().registerScopedListener(Runtime::get().kingscraft->getScreenManager().getCurrentShared<WorldScreen>());
        hotbar_.init(ui, static_cast<float>(extent_.width), static_cast<float>(extent_.height));
        deathScreen_.init(ui, static_cast<float>(extent_.width), static_cast<float>(extent_.height));

        crosshairStyle_ = ui.createStyle(UiStyle{
            .mode = RenderMode::Solid,
            .color1 = {1.0f, 1.0f, 1.0f, 0.9f},
        });
        crosshairH_.setAnchor({0.5f - 10.0f / DEFAULT_WINDOW_WIDTH,
                               0.5f - 1.0f / DEFAULT_WINDOW_HEIGHT}, {0.0f, 0.0f});
        crosshairH_.setNormalizedSize({20.0f / DEFAULT_WINDOW_WIDTH,
                                       2.0f / DEFAULT_WINDOW_HEIGHT});
        crosshairH_.setStyleIndex(crosshairStyle_.index());
        crosshairH_.setName("CrosshairH");
        ui.addElement(&crosshairH_);
        crosshairV_.setAnchor({0.5f - 1.0f / DEFAULT_WINDOW_WIDTH,
                               0.5f - 10.0f / DEFAULT_WINDOW_HEIGHT}, {0.0f, 0.0f});
        crosshairV_.setNormalizedSize({2.0f / DEFAULT_WINDOW_WIDTH,
                                       20.0f / DEFAULT_WINDOW_HEIGHT});
        crosshairV_.setStyleIndex(crosshairStyle_.index());
        crosshairV_.setName("CrosshairV");
        ui.addElement(&crosshairV_);
        ui.resize(static_cast<int>(extent_.width), static_cast<int>(extent_.height));

        // World-scoped bindings. Unlike the old Global Esc binding this context
        // only exists while this screen is alive, so Esc cannot tear down a
        // world that is no longer on screen.
        ActionRouter& actions = Runtime::get().kingscraft->getActionRouter();

        std::vector<Binding> worldBindings;
        worldBindings.reserve(1 + HOTBAR_SLOT_COUNT);
        worldBindings.push_back({{Keys::ESCAPE}, Action::OpenPauseMenu});
        for (int i = 0; i < HOTBAR_SLOT_COUNT; ++i) {
            worldBindings.push_back({{Keys::_1 + i}, hotbarAction(i)});
        }

        worldContext_ = actions.addContext(ContextSpec{
            .name = "world",
            .priority = 10,
            .bindings = std::move(worldBindings),
        });

        pauseSub_ = actions.subscribe(Action::OpenPauseMenu, [this](const ActionEvent& event) {
            if (event.phase != Phase::Pressed) return;
            // Handled at the top of tick(), after the current mailbox batch,
            // so tearing down this screen never happens inside a handler.
            pauseRequested_ = true;
        });

        for (int i = 0; i < HOTBAR_SLOT_COUNT; ++i) {
            hotbarSubs_[i] = actions.subscribe(hotbarAction(i), [i](const ActionEvent& event) {
                if (event.phase != Phase::Pressed) return;
                // Selection is Player state: Inventory owns the Hotbar, and
                // the UI only observes the snapshot published in tick().
                if (World* world = Runtime::get().kingscraft->getWorldManager().getWorld()) {
                    world->getPlayer().getInventory().selectSlot(i);
                }
            });
        }
    }

    void WorldScreen::refreshCursor() {
        auto* kingscraft = Runtime::get().kingscraft;
        if (!kingscraft) return;
        const World* world = kingscraft->getWorldManager().getWorld();
        const bool debug = Runtime::get().renderThread->getUI().isDebugModeOn();
        const bool death = world && world->getPlayer().isDead();
        kingscraft->setCursorType((debug || death) ? CursorType::Arrow : CursorType::Disabled);
    }

    void WorldScreen::onCursorTypeChange(CursorTypeChangeEvent& event) {
        // Sync Player/Camera on GameLogic whenever the authoritative cursor
        // type changes (regardless of which screen or system requested it).
        if (World* world = Runtime::get().kingscraft->getWorldManager().getWorld()) {
            world->getPlayer().onCursorTypeChanged(event.getType());
        }
    }

    void WorldScreen::tick(double dt) {
        // Esc is delivered as an action. Do the teardown here rather than in a
        // handler so this screen is never destroyed while its own handler is
        // on the stack.
        if (pauseRequested_) {
            pauseRequested_ = false;
            auto* kingscraft = Runtime::get().kingscraft;
            // Deferred: never destroy this screen while its tick() is on the
            // stack. ScreenManager swaps it in after we return.
            kingscraft->getScreenManager().queueScreen<MainMenuScreen>();
            kingscraft->getWorldManager().destroyWorld();
            return;
        }

        World& world = *Runtime::get().kingscraft->getWorldManager().getWorld();

        debugOverlay_.tick(Runtime::get().renderThread->getUI(), dt);

        refreshCursor();

        world.tick(dt);

        // The overlay is a view: publish the latest Inventory-owned Hotbar
        // snapshot on the same GameLogic thread that mutates player state.
        hotbar_.tick(Runtime::get().renderThread->getUI(), dt);

        VkExtent2D currentExtent = Runtime::get().renderThread->getRenderer().getExtent();
        if (currentExtent.width != extent_.width || currentExtent.height != extent_.height) {
            extent_ = currentExtent;
        }
    }

    void WorldScreen::onPlayerDeath(PlayerDeathEvent& event) {
        refreshCursor();
        deathScreen_.show(Runtime::get().renderThread->getUI());
    }

    void WorldScreen::onPlayerRespawn(PlayerRespawnEvent& event) {
        // refreshCursor() also accounts for debug mode still being on.
        refreshCursor();
        deathScreen_.hide(Runtime::get().renderThread->getUI());
    }

    void WorldScreen::onMetricsUpdate(MetricsUpdateEvent& event) {
        // Replaces ProfilingCaptureListener.
        ProfilingCapture& capture = Runtime::get().kingscraft->getProfilerCapture();
        if (capture.isActive()) {
            capture.feedFrame(event.getMetrics());
        }

        debugOverlay_.setFrame(event.getMetrics());
    }

    void WorldScreen::render(FrameScene& scene) {
    // The debug overlay is always live while this screen is active, so GPU and
    // pipeline queries are always enabled for it.
    scene.profilingQueriesEnabled = true;
    World& world = *Runtime::get().kingscraft->getWorldManager().getWorld();

    auto& settings = RendererSettings::get();

    // Explicit, and independent of how many chunks survived culling. The world
    // screen always draws the world pass and clears to sky, so a frame where the
    // culling pass yields nothing shows an empty sky rather than the menu's flat
    // gray.
    scene.background = WorldBackground::Sky;
    scene.ui.enabled = true;

    world.getPlayer().updateProjection(extent_, settings.fov,
                                           settings.nearPlane, settings.farPlane);

        glm::mat4 viewProj = world.getPlayer().getViewProj();
        scene.camera.viewProj = viewProj;

        scene.highlight.enabled = false;
        if (world.getPlayer().isCursorCaptured()) {
            const Camera& cam = world.getPlayer().getCamera();
            RaycastResult hit = raycast(cam.getPosition(), cam.getForward(), 8.0f,
                                          world);
            if (hit.hit) {
                scene.highlight.enabled = true;
                scene.highlight.position = glm::vec3(static_cast<float>(hit.x),
                                                     static_cast<float>(hit.y),
                                                     static_cast<float>(hit.z));
            }
        }

        terrainRenderer_.render(scene, world.getLoadedChunks(),
                                viewProj, world.getPlayer().getCamera().getPosition(),
                                settings.enableFrustumCulling,
                                worldChunkLookup, &world,
                                 worldChunkOcclusionGen, &world);
    }

    void WorldScreen::cleanup() {
        // Stop receiving events before tearing down UI/state they touch.
        worldEventsSub_.unsubscribe();

        // Remove every input registration before the UI elements go away.
        pauseSub_.reset();
        for (auto& sub : hotbarSubs_) sub.reset();
        worldContext_.reset();

        auto& ui = Runtime::get().renderThread->getUI();
        hotbar_.cleanup(ui);
        debugOverlay_.cleanup(ui);
        deathScreen_.cleanup(ui);
        ui.removeElement(&crosshairH_);
        ui.removeElement(&crosshairV_);
        if (auto* kingscraft = Runtime::get().kingscraft)
            kingscraft->setCursorType(CursorType::Arrow);
    }

    void WorldScreen::onScroll(double dx, double dy) {
        (void)dx;
        // Runs on GameLogic (InputThread routes scroll here). Selection lives
        // in Inventory-owned Hotbar; the overlay picks it up next tick.
        World& world = *Runtime::get().kingscraft->getWorldManager().getWorld();

        Inventory& inventory = world.getPlayer().getInventory();
        if (dy > 0) {
            inventory.selectSlot(inventory.getSelectedSlot() - 1);
        } else if (dy < 0) {
            inventory.selectSlot(inventory.getSelectedSlot() + 1);
        }
    }

    void WorldScreen::onMouseButton(int button, int action, int mods) {
        (void)mods;
        World& world = *Runtime::get().kingscraft->getWorldManager().getWorld();
        if (action != GLFW_PRESS) return;
        if (!world.getPlayer().isCursorCaptured()) return;

        const Camera& cam = world.getPlayer().getCamera();
        glm::vec3 origin = cam.getPosition();
        glm::vec3 dir = cam.getForward();

        auto hit = raycast(origin, dir, 8.0f, world);
        if (!hit.hit) return;

        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            EventManager::get().callEvent<BlockBreakEvent>(hit.x, hit.y, hit.z);
            return;
        }

        if (button != GLFW_MOUSE_BUTTON_RIGHT) return;

        static constexpr int faceNormals[6][3] = {
            {1, 0, 0},  {-1, 0, 0},
            {0, 1, 0},  {0, -1, 0},
            {0, 0, 1},  {0, 0, -1},
        };

        int placeX = hit.x + faceNormals[hit.face][0];
        int placeY = hit.y + faceNormals[hit.face][1];
        int placeZ = hit.z + faceNormals[hit.face][2];

        // Public inventory reads expose Item, not ItemStack.
        const Item* item = world.getPlayer().getInventory().getSelectedItem();
        if (!item) return;
        const auto* blockItem = dynamic_cast<const BlockItem*>(item);
        if (!blockItem) return;
        const Block* block = &blockItem->getBlock();

        const Block* replaced = world.getBlock(placeX, placeY, placeZ);

        EventManager::get().callEvent<BlockPlaceEvent>(placeX, placeY, placeZ, block, replaced, hit.face);
    }

} // namespace kc::engine
