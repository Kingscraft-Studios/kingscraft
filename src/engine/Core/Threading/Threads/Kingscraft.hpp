#pragma once

#include <atomic>
#include <memory>

#include "engine/Core/Threading/Threads/GenericThread.hpp"
#include "engine/Bus/Mailbox.hpp"
#include "engine/Bus/RequestHandle.hpp"
#include "engine/Core/Observability/Metrics/MetricsTypes.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/Screen/ScreenManager.hpp"
#include "engine/Core/World/WorldManager.hpp"
#include "engine/Input/ActionRouter.hpp"
#include "engine/Input/CursorType.hpp"
#include "engine/Renderer/UI/Debug/ProfilingCapture.hpp"
#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

class Kingscraft : public GenericThread{
public:

    void start() override;
    void run() override;
    void stop() override;
    void signalQuit() override;

    // Public Getters
    ScreenManager& getScreenManager() { return *screenManager; }
    WorldManager& getWorldManager() { return worldManager; }

    // GameLogic-only action dispatcher. Input actions arrive here as POD
    // events; handlers always run on this thread.
    ActionRouter& getActionRouter() { return actions_; }

    // Game-logic metrics for the current tick. Written by tick()/WorldScreen and
    // handed to Observability at the end of the tick; kept here so the render
    // thread never touches it directly.
    GameLogicMetrics& getCPUMetrics() { return cpu_; }

    // Owned here because start(), tick() and feedFrame() all run on GameLogic.
    // ProfilingCaptureListener reads this through Runtime on the same thread.
    ProfilingCapture& getProfilerCapture() { return profilerCapture_; }

    void setCursorType(CursorType cursor);
    void returnToMainMenu();

private:
    void tick();
    void registerAllKeys();
    void registerUICallbacks();

    SharedPtr<Mailbox> mailbox_;
    std::atomic<bool> running_{true};

    // Keeps the startup logo request alive so its Input-thread continuation
    // still runs after start() returns.
    RequestHandle<DecodedTextureData> logoRequest_;

    double prevTime_ = 0.0;
    double delta = 0.0;
    double tickAccumulator_ = 0.0;
    double cpuTickMs_ = 0.0;

    static constexpr double TICK_RATE = 100.0;
    static constexpr double TICK_INTERVAL = 1.0 / TICK_RATE;

    Ptr<ScreenManager> screenManager = MakePtr<ScreenManager>(*this);

    WorldManager worldManager;

    // Declared before the handles/subscriptions so they are destroyed first
    // (their RAII cleanup can still reach a live router/registry).
    ActionRouter actions_;
    ContextHandle globalContext_;
    ActionRouter::Subscription fullscreenSub_;
    ActionRouter::Subscription debugSub_;
    ActionRouter::Subscription logElementSub_;
    ActionRouter::Subscription profilerSub_;
    ActionRouter::Subscription dumpSub_;

    GameLogicMetrics cpu_;
    ProfilingCapture profilerCapture_;
    CursorType currentCursor_ = CursorType::Disabled;
};

}
