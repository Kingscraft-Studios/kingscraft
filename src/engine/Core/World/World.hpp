#pragma once

#include "engine/Core/World/Chunk/Chunk.hpp"
#include "engine/Core/World/Chunk/ChunkMesher.hpp"
#include "engine/Core/World/Generation/ITerrainGenerator.hpp"
#include "engine/Core/World/WorldMetadata.hpp"
#include "engine/Core/World/Chunk/BlockGrid.hpp"
#include <vector>
#include <array>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <cstdint>
#include <future>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <atomic>
#include <limits>

#include "engine/Core/World/Player/Player.hpp"

namespace kc::engine {

    class Block;
    class Biome;

    // How a new World should begin. Metadata is either restored from disk or
    // the world starts fresh; terrain initialisation happens in both cases.
    enum class WorldStartMode {
        Loaded,
        New,
    };

    class World {
    public:
        World(ITerrainGenerator& terrainGen, const WorldMetadata& metadata, WorldStartMode mode);
        ~World();

        void unloadChunk(int gridX, int gridZ);
        bool isChunkLoaded(int gridX, int gridZ) const;

        void tick(double dt);
        void flushPendingCleanup();
        void processCompletedChunks();
        void processGateRemeshResults();
        std::vector<Chunk*> getLoadedChunks() const;

        int getChunkSize() const { return chunkSize_; }
        int getHeight() const { return height_; }
        int getMinY() const { return minY_; }
        int getMaxY() const { return minY_ + height_ - 1; }
        // getSurfaceHeight reports minY - 1 for an unloaded column, so compare
        // against getMinY() rather than against 0.
        static constexpr int UNLOADED_SURFACE = std::numeric_limits<int>::min();

        // Global block-data counter. Kept for consumers that have no per-chunk
        // context; occlusion uses the per-chunk counter below so an edit in one
        // column does not invalidate every column's cached reach stamps.
        uint64_t getMutationGen() const { return mutationGen_.load(std::memory_order_relaxed); }

        // Bumped only when an edit changes OCEAN_FLOOR for this chunk column --
        // the only heightmap value the occlusion ray pass samples.
        uint64_t getChunkOcclusionGen(int gridX, int gridZ) const;

        const Chunk* getChunk(int gridX, int gridZ) const;

        bool setBlock(int worldX, int worldY, int worldZ, const Block& block);
        const Block* getBlock(int worldX, int worldY, int worldZ) const;
        int getSurfaceHeight(int worldX, int worldZ) const;
        const Biome* getBiomeAt(int worldX, int worldZ) const;
        void remeshDirtyChunks();

        static int worldToGrid(float worldCoord, int chunkSize);

        Player& getPlayer() { return player_; }
        const Player& getPlayer() const { return player_; }

        // Debug switch: when false only edited chunks are saved to regions;
        // when true every loaded chunk is recorded -- immediately on enable and
        // again as each one unloads. Toggled at runtime (F5): the first press
        // starts recording, the second stops and flushes the region dump.
        bool getSaveAllChunks() const { return saveAllChunks_.load(std::memory_order_relaxed); }
        void setSaveAllChunks(bool on) { saveAllChunks_.store(on, std::memory_order_relaxed); }

        // Stages every chunk currently held in memory for the region dump,
        // regardless of the saveAllChunks switch. Unedited chunks are otherwise
        // only written when they unload, so a chunk still in view would never be
        // captured; the F5 handler calls this so "record" includes the loaded
        // area immediately rather than only what streams out afterwards.
        void dumpLoadedChunks();

    private:
        struct ChunkGenResult {
            int gx;
            int gz;
            std::unique_ptr<Chunk> chunk;
        };

        struct GateRemeshResult {
            int gx;
            int gz;
            uint8_t mask;               // gates evaluated (bits 2..5 = PosZ,NegZ,PosX,NegX)
            std::vector<SubChunk> slabs; // 1 per sub-chunk: the freshly emitted gate faces
        };

        struct ChunkEditResult {
            int gx;
            int gz;
            SubChunkMask mask;           // subchunks rebuilt (1 bit per subchunk)
            std::vector<SubChunk> subs; // rebuilt geometry, one per set bit (ascending)
        };

        Chunk* getChunk(int gridX, int gridZ);

        void loadChunkSync(int gridX, int gridZ);
        void noiseThreadFunc();
        void meshThreadFunc();
        // Phase 3 prefetch ring: loads the ring just outside render distance and
        // parks it in prefetchCache_ (never meshed/rendered). Runs on its own
        // worker so speculative IO never steals a generation worker.
        void prefetchThreadFunc();
        // Moves a parked prefetch grid out for rendering (nullptr if none).
        BlockGridPtr takePrefetched(uint64_t key);
        void markNeighborsForBorder(int gx, int gz);
        void queueGateRemesh(int gx, int gz, int gate);
        void processEditResults();

        static constexpr int HIGH_PRIO_RADIUS = 1;
        static constexpr int MAX_REQUESTS_PER_FRAME = 50;
        static constexpr int MAX_REMESH_PER_FRAME = 16;
        static constexpr int CLEANUP_DELAY = 4;
        // Prefetch ring additions per frame (base ring enqueue budget). The
        // ring is scanned every tick and deduped, so this only bounds a burst.
        static constexpr int MAX_PREFETCH_PER_FRAME = 40;

        // How many threads generate chunk blocks at once.
        //
        // Generation is the long pole in streaming a view: tens of milliseconds
        // per 16x16 chunk, and nothing else in the loop comes close. It is also
        // pure CPU work on data that does not change mid-generation, so it is the
        // one place where more threads pay off directly.
        //
        // 3 is deliberate rather than hardware_concurrency-derived. Generation
        // also competes with the game thread, the mesher and the render thread,
        // so past a handful of generators the extra threads mostly take CPU away
        // from the mesher instead of finishing chunks faster. Raise it if the
        // throughput log shows the mesher idling; lower it if meshing starves.
        static constexpr int GEN_WORKERS = 3;

        ITerrainGenerator& terrainGen_;
        int chunkSize_;
        int height_;
        int minY_;
        WorldMetadata metadata_;
        std::unordered_map<uint64_t, std::unique_ptr<Chunk>> chunks_;
        std::array<std::vector<std::unique_ptr<Chunk>>, CLEANUP_DELAY + 1> pendingCleanup_;
        uint64_t frameCount_ = 0;

        // One entry per generation thread (GEN_WORKERS). Each waits on the same
        // noiseCV_ and pops from the same pendingGen_ queue, so the work splits
        // itself; all of them are joined in the destructor.
        std::vector<std::shared_future<void>> noiseDones_;
        std::atomic<bool> noiseRunning_{true};
        std::condition_variable noiseCV_;

        std::shared_future<void> meshDone_;
        std::atomic<bool> meshRunning_{true};
        std::condition_variable meshCV_;

        // Prefetch worker (one thread). Speculative IO for the ring outside
        // render distance; joined in the destructor. prefetchMutex_ guards the
        // three prefetch containers together so a grid can never be parked
        // without its key or vice versa. Nothing here is ever rendered until a
        // real request claims it via takePrefetched().
        std::shared_future<void> prefetchDone_;
        std::atomic<bool> prefetchRunning_{true};
        std::condition_variable prefetchCV_;
        std::mutex prefetchMutex_;
        std::deque<std::pair<int,int>> prefetchQueue_;             // keys awaiting a load
        std::unordered_set<uint64_t> prefetchKeys_;               // queued OR loading OR parked
        std::unordered_set<uint64_t> prefetchLoading_;            // keys the worker is currently loading
        std::unordered_map<uint64_t, BlockGridPtr> prefetchCache_; // parked grids

        // Prefetch statistics (R4)
        std::atomic<uint64_t> prefetchHits_{0};
        std::atomic<uint64_t> prefetchQueuedCancels_{0};
        std::atomic<uint64_t> prefetchInflightCancels_{0};

        // Streaming throughput counters. Generation is now several threads and
        // meshing is still one, so the interesting question after this change is
        // no longer "is generation slow" but "has generation simply handed the
        // bottleneck to the mesher". logThroughput() keeps the per-window
        // snapshots current for diagnostics.
        std::atomic<uint64_t> genChunksDone_{0};
        std::atomic<uint64_t> meshChunksDone_{0};
        std::atomic<uint64_t> throughputLogMicros_{0};
        // Written only by whichever worker wins the log slot below, so these
        // need no synchronisation of their own.
        uint64_t lastGenCount_ = 0;
        uint64_t lastMeshCount_ = 0;
        uint64_t lastRegionLoads_ = 0;
        uint64_t lastRegionLockWaitNs_ = 0;
        void logThroughput();

        std::mutex queueMutex_;   // guards the hand-off queues both threads share

        std::deque<std::pair<int,int>> pendingGen_;
        std::deque<uint64_t> toMesh_;              // block data ready, awaiting meshing
        std::deque<ChunkGenResult> completedGen_;
        std::unordered_set<uint64_t> pendingRequests_;
        std::deque<uint64_t> remeshQueue_;
        std::deque<GateRemeshResult> completedGateRemesh_;
        std::unordered_map<uint64_t, uint8_t> remeshGates_;
        std::deque<uint64_t> editQueue_;           // block edits awaiting mesher rebuild
        std::unordered_map<uint64_t, SubChunkMask> editMasks_; // queued subchunk masks per key
        std::deque<ChunkEditResult> completedEdits_;
        int remeshRequestsThisTick_ = 0;

        bool hasCenter_ = false;
        int lastCenterX_ = 0;
        int lastCenterZ_ = 0;

        // Movement history for directional generation priority.
        float prevCameraX_ = 0.0f;
        float prevCameraZ_ = 0.0f;
        float moveDirX_ = 1.0f;
        float moveDirZ_ = 0.0f;
        bool hasMoveDir_ = false;

        std::unordered_map<uint64_t, BlockGridPtr> blockCache_;
        mutable std::mutex cacheMutex_;

        // Chunks edited since load (setBlock). Only these are serialized and staged
        // for the region overlay; unedited chunks regenerate from the seed and
        // are never written to disk. When saveAllChunks_ is on, every loaded
        // chunk gets staged instead.
        std::unordered_set<uint64_t> unsavedChunks_;
        std::atomic<bool> saveAllChunks_{false};

        mutable std::vector<Chunk*> chunkCache_;
        mutable bool chunkCacheDirty_ = false;

        std::atomic<uint64_t> mutationGen_{0};

        // Guarded by cacheMutex_. Sparse: only chunks with occlusion-changing
        // edits get an entry, so unedited chunks compare as generation 0.
        std::unordered_map<uint64_t, uint64_t> occlusionGen_;

        Player player_;
    };

} // namespace kc::engine
