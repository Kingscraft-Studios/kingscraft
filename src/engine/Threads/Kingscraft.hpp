#pragma once

#include <atomic>
#include <functional>
#include <memory>

#include "engine/Threads/BaseThread.hpp"
#include "engine/Bus/Mailbox.hpp"
#include "engine/Bus/RequestHandle.hpp"
#include "engine/Core/Observability/Metrics/MetricsTypes.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/Screen/ScreenManager.hpp"
#include "engine/Core/World/Biomes/BiomeProvider.hpp"
#include "engine/Core/World/Generation/Generators/TerrainGenerator.hpp"
#include "engine/Core/World/WorldManager.hpp"
#include "engine/Input/ActionRouter.hpp"
#include "engine/Core/Config/RendererSettings.hpp"
#include "engine/Util/TimeUtil.hpp"

namespace kc::engine {

class Kingscraft : public BaseThread{
public:

    ~Kingscraft() override;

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

    template<typename T, typename... Args>
    void setScreen(Args&&... args) {
        screenManager->setScreen<T>(std::forward<Args>(args)...);
    }

    double getDelta() { return dt_; }

    // Game-logic metrics for the current tick. Written by tick()/WorldScreen and
    // handed to Observability at the end of the tick; kept here so the render
    // thread never touches it directly.
    GameLogicMetrics& getCPUMetrics() { return cpu_; }

    // Biome encoding at the player's feet, updated each tick on this thread,
    // read atomically from the renderer thread (UiDebugOverlay).
    uint64_t getCurrentBiome() { return currentBiomeEncoded_.load(std::memory_order_relaxed); }

    // FLY state for the debug overlay (double-jump fly mode).
    bool isPlayerFlying() { return playerFlying_.load(std::memory_order_relaxed); }

private:
    void tick();
    void registerAllKeys();
    void registerUICallbacks();

    std::shared_ptr<Mailbox> mailbox_;

    // Keeps the startup logo request alive so its Input-thread continuation
    // still runs after start() returns.
    RequestHandle<DecodedTextureData> logoRequest_;

    double prevTime_ = 0.0;
    double dt_ = 0.0;
    double tickAccumulator_ = 0.0;
    double cpuTickMs_ = 0.0;

    static constexpr double TICK_RATE = 100.0;
    static constexpr double TICK_INTERVAL = 1.0 / TICK_RATE;

    std::unique_ptr<ScreenManager> screenManager = std::make_unique<ScreenManager>();

    WorldManager worldManager;

    // Declared before the handles/subscriptions so they are destroyed first
    // (their RAII cleanup can still reach a live router/registry).
    ActionRouter actions_;
    ContextHandle globalContext_;
    ActionRouter::Subscription fullscreenSub_;
    ActionRouter::Subscription debugSub_;
    ActionRouter::Subscription logElementSub_;
    ActionRouter::Subscription profilerSub_;
    ActionRouter::Subscription reloadSub_;
    ActionRouter::Subscription dumpSub_;

    std::atomic<uint64_t> currentBiomeEncoded_{0};
    std::atomic<bool> playerFlying_{false};

    GameLogicMetrics cpu_;
};

}
