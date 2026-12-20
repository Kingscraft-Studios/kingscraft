#include "engine/Core/Screen/WorldScreen.hpp"

#include <utility>
#include <vector>

#include "engine/Bus/MessageBus.hpp"
#include "engine/Core/World/World.hpp"
#include "engine/Event/Core/EventManager.hpp"
#include "engine/Event/Events/BlockBreakEvent.hpp"
#include "engine/Event/Events/BlockPlaceEvent.hpp"
#include "engine/Renderer/UI/Debug/ProfilingCapture.hpp"
#include "engine/Renderer/UI/UiWrapper.hpp"
#include "engine/Renderer/UI/Engine/UiStyle.hpp"
#include "engine/Core/Config/RendererSettings.hpp"
#include "engine/Core/Config/Constants.hpp"
#include "engine/Core/Input/Keys.hpp"
#include "engine/Core/World/Physics/Raycast.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/Items/BlockItem.hpp"
#include "engine/Core/Items/ItemStack.hpp"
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

    WorldScreen::~WorldScreen() {
        cleanup();
    }

    void WorldScreen::init() {
        World* worldPtr = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!worldPtr) {
            // Should be unreachable: WorldManager::createWorld's callback only
            // runs after the world is published. Fail-safe rather than deref.
            LogUtils::error(ThreadName::GameLogic,
                "World", "WorldScreen::init: no active world; aborting screen setup");
            return;
        }
        World& world = *worldPtr;
        auto& ui = Runtime::get().renderThread->getUI();

        world.getPlayer().setCaptured(true);
        updateUiCapture();

        debugOverlay_ = std::make_shared<UiDebugOverlay>();
        debugOverlay_->init(ui, static_cast<float>(extent_.width), static_cast<float>(extent_.height));
        debugOverlayActive_ = true;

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
            .captureText = false,
            .bindings = std::move(worldBindings),
        });

        pauseSub_ = actions.subscribe(Action::OpenPauseMenu, [this](const ActionEvent& event) {
            if (event.phase != Phase::Pressed) return;
            // Handled at the top of tick(), after the current mailbox batch,
            // so tearing down this screen never happens inside a handler.
            pauseRequested_ = true;
        });

        for (int i = 0; i < HOTBAR_SLOT_COUNT; ++i) {
            hotbarSubs_[i] = actions.subscribe(hotbarAction(i), [this, i](const ActionEvent& event) {
                if (event.phase != Phase::Pressed) return;
                // GameLogic updates the UI data here; the Renderer only reads
                // it. UiGuard makes the mutation safe.
                hotbar_.selectSlot(Runtime::get().renderThread->getUI(), i);
            });
        }
    }

    void WorldScreen::updateUiCapture() {
        const bool enabled = debugCapture_ || deathCapture_;
        if (enabled) {
            if (!uiContext_) {
                uiContext_ = Runtime::get().kingscraft->getActionRouter().addContext(ContextSpec{
                    .name = "world-ui",
                    .priority = 100,
                    .captureText = true,
                    .bindings = {},
                });
            }
            MessageBus::Get().send(ThreadName::Input, []() {
                if (auto* input = Runtime::get().inputThread)
                    input->setCursorType(GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            });
        } else {
            uiContext_.reset();
            MessageBus::Get().send(ThreadName::Input, []() {
                if (auto* input = Runtime::get().inputThread)
                    input->setCursorType(GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            });
        }
    }

    void WorldScreen::tick(double dt) {
        // Esc is delivered as an action. Do the teardown here rather than in a
        // handler so this screen is never destroyed while its own handler is
        // on the stack.
        if (pauseRequested_) {
            pauseRequested_ = false;
            auto* kingscraft = Runtime::get().kingscraft;
            kingscraft->getWorldManager().destroyWorld();
            // Deferred: never destroy this screen while its tick() is on the
            // stack. ScreenManager swaps it in after we return.
            kingscraft->getScreenManager().queueScreen<MainMenuScreen>(kingscraft->getActionRouter());
            return;
        }

        World* worldPtr = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!worldPtr) return;
        World& world = *worldPtr;

        if (debugOverlayActive_ && debugOverlay_) {
            debugOverlay_->tick(Runtime::get().renderThread->getUI(), dt);
        }

        bool debug = Runtime::get().renderThread->getUI().isDebugModeOn();

        if (debug != wasDebugOn_ && !world.getPlayer().isDead()) {
            wasDebugOn_ = debug;
            debugCapture_ = debug;
            updateUiCapture();
            if (debug) {
                world.getPlayer().setCaptured(false);
            } else {
                world.getPlayer().setCaptured(true);
            }
            world.getPlayer().resetMouse();
        }

        world.tick(dt);

        VkExtent2D currentExtent = Runtime::get().renderThread->getRenderer().getExtent();
        if (currentExtent.width != extent_.width || currentExtent.height != extent_.height) {
            extent_ = currentExtent;
        }
    }

    void WorldScreen::onPlayerDeath(PlayerDeathEvent& event) {
        World* worldPtr = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!worldPtr) return;
        World& world = *worldPtr;
        deathCapture_ = true;
        updateUiCapture();
        world.getPlayer().setCaptured(false);
        world.getPlayer().resetMouse();
        deathScreen_.show(Runtime::get().renderThread->getUI());
    }

    void WorldScreen::onPlayerRespawn(PlayerRespawnEvent& event) {
        World* worldPtr = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!worldPtr) return;
        World& world = *worldPtr;
        deathCapture_ = false;
        updateUiCapture();
        // Debug capture may still be active after respawn; keep the cursor
        // usable in that case instead of blindly re-capturing it.
        world.getPlayer().setCaptured(!(debugCapture_ || deathCapture_));
        world.getPlayer().resetMouse();
        deathScreen_.hide(Runtime::get().renderThread->getUI());
    }

    void WorldScreen::onMetricsUpdate(MetricsUpdateEvent& event) {
        // Replaces ProfilingCaptureListener.
        ProfilingCapture& capture = Runtime::get().kingscraft->getProfilerCapture();
        if (capture.isActive()) {
            capture.feedFrame(event.getMetrics());
        }

        if (!debugOverlayActive_ || !debugOverlay_) return;
        debugOverlay_->setFrame(event.getMetrics());
    }

    void WorldScreen::render(FrameScene& scene) {
    // Publish whether a live stats overlay needs GPU/pipeline queries. Do this
    // before the early-out so even an empty world frame carries the flag.
    scene.profilingQueriesEnabled = debugOverlayActive_ || Runtime::get().kingscraft->getProfilerCapture().isActive();

    World* worldPtr = Runtime::get().kingscraft->getWorldManager().getWorld();
    if (!worldPtr) {
        // World destroyed between ticks (or screen outliving its session):
        // FrameExchange already reset this buffer to the empty-sky defaults,
        // so just skip filling it instead of dereferencing a null world.
        return;
    }
    World& world = *worldPtr;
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
            RaycastHit hit = raycastBlock(cam.getPosition(), cam.getForward(), 8.0f,
                                          world);
            if (hit.hit) {
                scene.highlight.enabled = true;
                scene.highlight.position = glm::vec3(static_cast<float>(hit.x),
                                                     static_cast<float>(hit.y),
                                                     static_cast<float>(hit.z));
            }
        }

        double frustumMs = 0.0, drawMs = 0.0;
        uint32_t visibleChunks = 0, visibleSubChunks = 0;
        uint32_t occlusionTested = 0, occlusionRemoved = 0;
        terrainRenderer_.render(scene, world.getLoadedChunks(),
                                viewProj, world.getPlayer().getCamera().getPosition(),
                                settings.enableFrustumCulling,
                                worldChunkLookup, &world,
                                &frustumMs, &drawMs, &visibleChunks,
                                &visibleSubChunks, &occlusionTested,
                                &occlusionRemoved,
                                 worldChunkOcclusionGen, &world);

        auto& cpuMetrics = Runtime::get().kingscraft->getCPUMetrics();
        cpuMetrics.frustumMs = frustumMs;
        cpuMetrics.drawMs = drawMs;
        cpuMetrics.visibleChunks = visibleChunks;
        cpuMetrics.visibleSubChunks = visibleSubChunks;
        cpuMetrics.occlusionTested = occlusionTested;
        cpuMetrics.occlusionRemoved = occlusionRemoved;
    }

    void WorldScreen::cleanup() {
        if (cleanedUp_) return;
        cleanedUp_ = true;

        // Stop receiving events before tearing down UI/state they touch.
        worldEventsSub_.unsubscribe();

        // Remove every input registration before the UI elements go away.
        pauseSub_.reset();
        for (auto& sub : hotbarSubs_) sub.reset();
        uiContext_.reset();
        worldContext_.reset();

        auto& ui = Runtime::get().renderThread->getUI();
        hotbar_.cleanup(ui);
        if (debugOverlay_) {
            debugOverlayActive_ = false;
            debugOverlay_->cleanup(ui);
            debugOverlay_.reset();
        }
        deathScreen_.cleanup(ui);
        ui.removeElement(&crosshairH_);
        ui.removeElement(&crosshairV_);
        if (Runtime::get().inputThread && Runtime::get().inputThread->isInitialized()) {
            MessageBus::Get().send(ThreadName::Input, []() {
                if (auto* input = Runtime::get().inputThread)
                    input->setCursorType(GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            });
        }
    }

    void WorldScreen::onScroll(double dx, double dy) {
        (void)dx;
        // Runs on GameLogic (InputThread routes scroll here). selectSlot only
        // changes UI data under UiGuard; the Renderer reads it.
        if (dy > 0) {
            hotbar_.selectSlot(Runtime::get().renderThread->getUI(),
                               hotbar_.getSelectedSlot() - 1);
        } else if (dy < 0) {
            hotbar_.selectSlot(Runtime::get().renderThread->getUI(),
                               hotbar_.getSelectedSlot() + 1);
        }
    }

    bool WorldScreen::canAcceptItem(const Item& item) const {
        return hotbar_.canAcceptItem(item);
    }

    void WorldScreen::addItemToHotbar(const Item& item, int count) {
        hotbar_.addItem(Runtime::get().renderThread->getUI(), item, count);
    }

    bool WorldScreen::consumeSelectedItem(int count) {
        return hotbar_.consumeSelected(Runtime::get().renderThread->getUI(), count);
    }

    void WorldScreen::onMouseButton(int button, int action, int mods) {
        (void)mods;
        World* worldPtr = Runtime::get().kingscraft->getWorldManager().getWorld();
        if (!worldPtr) return;
        World& world = *worldPtr;
        if (action != GLFW_PRESS) return;
        if (!world.getPlayer().isCursorCaptured()) return;

        const Camera& cam = world.getPlayer().getCamera();
        glm::vec3 origin = cam.getPosition();
        glm::vec3 dir = cam.getForward();

        auto hit = raycastBlock(origin, dir, 8.0f, world);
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

        // Slots hold stacks; only block-backed items can be placed.
        const ItemStack* stack = hotbar_.getSlotStack(hotbar_.getSelectedSlot());
        if (!stack) return;
        const Block* block = stack->getBlock();
        if (!block) return;

        const uint64_t replacedEnc = world.getBlock(placeX, placeY, placeZ);
        const Block* replaced = Registry<Block>::getRegistry().get(replacedEnc);

        EventManager::get().callEvent<BlockPlaceEvent>(
            placeX, placeY, placeZ, block, replaced, hit.face);
    }

} // namespace kc::engine
