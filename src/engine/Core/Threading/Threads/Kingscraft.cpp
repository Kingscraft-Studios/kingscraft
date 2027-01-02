#include "engine/Core/Threading/Threads/Kingscraft.hpp"

#include "engine/Bus/MessageBus.hpp"
#include "engine/Event/Core/EventManager.hpp"
#include "engine/Event/Events/CursorTypeChangeEvent.hpp"
#include "engine/Input/Keys.hpp"
#include "engine/Core/Screen/WorldScreen.hpp"
#include "engine/Core/Threading/Threads/Engine.hpp"
#include "engine/Core/Threading/Threads/IO.hpp"
#include "engine/Util/TimeUtil.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/SharedPtr.hpp"

#include <chrono>
#include <thread>

#include "engine/Core/Screen/MainMenuScreen.hpp"
#include "engine/Core/Threading/Runtime.hpp"

namespace kc::engine {

    void Kingscraft::start() {
        mailbox_ = MakeSharedPtr<Mailbox>();
        MessageBus::Get().subscribe(ThreadName::GameLogic, mailbox_);

        auto logoRequest = MessageBus::Get().request<DecodedTextureData>(ThreadName::Engine, [] {
            return IO::Get().getBuiltinTemplates().getTextureTemplate().loadDecoded("resources/textures/logo/Kingscraft-Logo.png");
        });

        if (logoRequest.enqueued()) {
            logoRequest.then_on(ThreadName::Input, [](DecodedTextureData tex) {
                if (tex.isValid())
                    Runtime::get().inputThread->setIcon(tex.pixels.data(), tex.width, tex.height);
            }, [](RequestStatus status, const std::string& reason) {
                LogUtils::warn(ThreadName::Input, "Core", StringUtils::build(
                    "Logo texture request failed (status {}): {}", static_cast<int>(status), reason));
            });
            logoRequest_ = std::move(logoRequest);
        } else {
            LogUtils::warn(ThreadName::GameLogic, "Core", "Logo texture request could not be enqueued");
        }

        prevTime_ = TimeUtil::uptimeSeconds();

        // The InputSystem owns this registry; the router is the GameLogic-side
        // handle used to add contexts and subscribe to actions.
        actions_.setRegistry(Runtime::get().inputThread->getInputSystem().getRegistry());

        registerAllKeys();
        registerUICallbacks();
        screenManager->setScreen<MainMenuScreen>();
    }

    void Kingscraft::run() {

        while (running_ && !Runtime::get().inputThread->shouldClose()) {
            Message msg;
            while (mailbox_->try_pop(msg)) {
                if (msg.payload) msg.payload();
            }

            tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        stop();
    }

    void Kingscraft::signalQuit() {
        running_ = false;
        if (mailbox_) {
            mailbox_->stop();
        }
    }

    void Kingscraft::stop() {
        // Tear screens/world down while the router and registry are still alive
        // so every RAII context/subscription can unregister cleanly.
        screenManager.reset();
        worldManager.destroyWorld();

        globalContext_.reset();
        fullscreenSub_.reset();
        debugSub_.reset();
        logElementSub_.reset();
        profilerSub_.reset();
        dumpSub_.reset();
        actions_.setRegistry(nullptr);

        MessageBus::Get().unsubscribe(ThreadName::GameLogic);
    }


    void Kingscraft::tick() {
        double currentTime = TimeUtil::uptimeSeconds();
        delta = currentTime - prevTime_;
        prevTime_ = currentTime;
        if (delta > 0.25) delta = 0.25;

        tickAccumulator_ += delta;
        double tickStart = TimeUtil::uptimeSeconds();
        while (tickAccumulator_ >= TICK_INTERVAL) {
            // Tick Within 100hz Timer
            if (screenManager->hasScreen()) {
                screenManager->tick(TICK_INTERVAL);
            }
            tickAccumulator_ -= TICK_INTERVAL;
        }

        cpuTickMs_ = (TimeUtil::uptimeSeconds() - tickStart) * 1000.0;

        // Tick the capture on the same thread that starts and feeds it, so the
        // sample vectors are never read while feedFrame() appends.
        profilerCapture_.tick(delta);

        // Publish diagnostics from the LAST tick's CPU metrics (cpu_ still holds
        // them) plus the renderer's latest GPU sample, before this tick mutates
        // cpu_. Fires MetricsUpdateEvent for the listeners (profiler fed every
        // tick, overlay self-throttles).
        MetricsExchange& metricsExchange = Engine::Get().getMetricsExchange();
        const RenderThreadMetrics& gpu = metricsExchange.readMetrics();

        Engine::Get().getDiagnostics().update(cpu_, gpu);

        metricsExchange.endRead();

        FrameExchange& exchange = Engine::Get().getFrameExchange();
        FrameScene* scene = exchange.writeFrame();
        if (!scene) {
            return;
        }

        if (screenManager->hasScreen()) {
            screenManager->render(*scene);
        }

        // Set Statistics
        scene->stats.delta = delta;
        scene->stats.cpuTickMs = cpuTickMs_;

        GameLogicMetrics& cpuMetrics = cpu_;
        cpuMetrics.delta = delta;
        cpuMetrics.tickMs = cpuTickMs_;
        exchange.publish();
    }

    void Kingscraft::returnToMainMenu() {
        if (!dynamic_cast<WorldScreen*>(screenManager->getCurrent())) return;

        screenManager->setScreen<MainMenuScreen>(ScreenManager::afterActivation([this]() {
            worldManager.destroyWorld();
        }));
    }

    void Kingscraft::setCursorType(CursorType cursor) {
        if (cursor == currentCursor_) return;
        const CursorType previous = currentCursor_;
        currentCursor_ = cursor;

        // Translate once via CursorType.hpp; GLFW itself is thread-affine and
        // is applied on InputThread. That call also publishes CursorState.
        const CursorSpec spec = toGlfwCursor(cursor);
        MessageBus::Get().send(ThreadName::Input, [cursor, spec]() {
            Runtime::get().inputThread->setCursorType(cursor, spec);
        });

        // WorldScreen's listener syncs Player / Camera on this thread.
        EventManager::get().callEvent<CursorTypeChangeEvent>(cursor, previous);
    }

    // All handlers below run on the GameLogic thread. Anything that touches
    // InputThread or RenderThread is marshaled through MessageBus; the router
    // never auto-marshals, because one action often needs work on several
    // threads (F11 toggles the window and recreates the swapchain).
    void Kingscraft::registerAllKeys() {
        globalContext_ = actions_.addContext(ContextSpec{
            .name = "global",
            .priority = 0,
            .bindings = {
                {{Keys::F11}, Action::ToggleFullscreen},
                {{Keys::F3, Keys::F6}, Action::ToggleDebug},
                {{Keys::F7}, Action::LogSelectedElement},
                {{Keys::F8}, Action::StartProfiler},
                {{Keys::F5}, Action::DumpRegions},
            },
        });

        fullscreenSub_ = actions_.subscribe(Action::ToggleFullscreen, [](const ActionEvent& event) {
            if (event.phase != Phase::Pressed) return;

            MessageBus::Get().send(ThreadName::Input, []() {
                Runtime::get().inputThread->toggleFullscreen();
            });
            MessageBus::Get().send(ThreadName::Renderer, []() {
                Runtime::get().renderThread->recreateSwapchain(true);
            });
        });

        debugSub_ = actions_.subscribe(Action::ToggleDebug, [](const ActionEvent& event) {
            if (event.phase != Phase::Pressed) return;

            MessageBus::Get().send(ThreadName::Renderer, []() {
                auto& ui = Runtime::get().renderThread->getUI();
                ui.setDebugMode(!ui.isDebugModeOn());
            });
        });

        logElementSub_ = actions_.subscribe(Action::LogSelectedElement, [](const ActionEvent& event) {
            if (event.phase != Phase::Pressed) return;

            MessageBus::Get().send(ThreadName::Renderer, []() {
                auto& ui = Runtime::get().renderThread->getUI();
                if (ui.isDebugModeOn())
                    ui.logSelectedElementPosition();
            });
        });

        profilerSub_ = actions_.subscribe(Action::StartProfiler, [this](const ActionEvent& event) {
            if (event.phase != Phase::Pressed) return;

            // The capture is owned by Kingscraft and fed by
            // ProfilingCaptureListener on this thread, so start() stays here too.
            if (!profilerCapture_.isActive())
                profilerCapture_.start();
        });

        dumpSub_ = actions_.subscribe(Action::DumpRegions, [](const ActionEvent& event) {
            if (event.phase != Phase::Pressed) return;

            // Region-dump debug switch. First press records every chunk: those
            // already loaded are staged right away, and the rest are staged as
            // they unload. A second press stops recording and flushes the
            // staged regions to disk.
            auto* world = Runtime::get().kingscraft->getWorldManager().getWorld();
            if (!world) return;

            if (world->getSaveAllChunks()) {
                world->dumpLoadedChunks();
                world->setSaveAllChunks(false);
                if (!IO::Get().getBuiltinTemplates().getRegionTemplate().flush())
                    LogUtils::error(ThreadName::GameLogic, "World", "SaveAllChunks: flush failed");
            } else {
                world->setSaveAllChunks(true);
                world->dumpLoadedChunks();
                LogUtils::info(ThreadName::GameLogic, "World", "SaveAllChunks: ON (recording loaded + unloaded chunks)");
            }
        });
    }

    void Kingscraft::registerUICallbacks() {
        Runtime::get().renderThread->getUI().registerButtonHandler(BTN_QUIT_GAME, []() {
                MessageBus::Get().send(ThreadName::Input, []() {
                    Runtime::get().inputThread->setWindowClose();
                });
            });

        // UI handlers execute on the Renderer; resolve the game state through
        // Runtime on GameLogic instead of capturing this Kingscraft instance.
        Runtime::get().renderThread->getUI().registerButtonHandler(BTN_ENTER_WORLD, []() {
            MessageBus::Get().send(ThreadName::GameLogic, []() {
                auto* kingscraft = Runtime::get().kingscraft;

                kingscraft->getWorldManager().createWorld([kingscraft](bool success) {
                    if (!success) {
                        LogUtils::error(ThreadName::GameLogic, "World", "Failed to create World Session");
                        return;
                    }
                    World* world = kingscraft->getWorldManager().getWorld();
                    if (!world) {
                        LogUtils::error(ThreadName::GameLogic, "World",
                                        "World creation succeeded without an active world");
                        return;
                    }
                    kingscraft->getScreenManager().setScreen<WorldScreen>(*world);
                });
            });
        });

        Runtime::get().renderThread->getUI().registerButtonHandler(BTN_RESPAWN, []() {
            MessageBus::Get().send(ThreadName::GameLogic, []() {
            auto* world = Runtime::get().kingscraft->getWorldManager().getWorld();
            if (!world) return;

            world->getPlayer().respawn();
            });
        });
    }

}
