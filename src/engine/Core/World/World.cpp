#include "engine/Core/World/World.hpp"
#include "engine/Core/World/Chunk/ChunkKey.hpp"
#include "engine/Core/World/Chunk/BlockGrid.hpp"
#include "engine/Core/World/Chunk/ChunkMeshContext.hpp"
#include "engine/Core/World/Chunk/Location.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <string>

#include "engine/Bus/MessageBus.hpp"
#include "engine/Core/Threading/Runtime.hpp"
#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/World/Biomes/Biome.hpp"
#include "engine/Core/World/Biomes/Biomes.hpp"
#include "engine/Core/World/Physics/Gravity.hpp"
#include "engine/Event/Core/EventManager.hpp"
#include "engine/Event/Events/BlockChangedEvent.hpp"
#include "engine/Event/Events/ChunkLoadedEvent.hpp"
#include "engine/Event/Events/ChunkUnloadedEvent.hpp"
#include "engine/Core/Config/RendererSettings.hpp"
#include "engine/Core/Threading/Threads/InputThread.hpp"
#include "engine/Core/Threading/Threads/IO.hpp"
#include "engine/Core/Threading/Threads/Kingscraft.hpp"
#include "engine/Core/Threading/Threads/RenderThread.hpp"
#include "engine/Core/Threading/WorkerPool.hpp"

namespace {

    std::vector<const kc::engine::Block*> extractEdgeStrip(
        const kc::engine::BlockGrid& grid, int N, int h, int edgeDir)
    {
        using kc::engine::Location;
        std::vector<const kc::engine::Block*> strip(static_cast<size_t>(h) * N, nullptr);
        if (edgeDir < 2) {
            int x = (edgeDir == 0) ? 0 : (N - 1);
            for (int y = 0; y < h; ++y)
                for (int z = 0; z < N; ++z)
                    strip[static_cast<size_t>(y) * N + z] = grid.get(Location(x, y, z));
        } else {
            int z = (edgeDir == 2) ? 0 : (N - 1);
            for (int y = 0; y < h; ++y)
                for (int xc = 0; xc < N; ++xc)
                    strip[static_cast<size_t>(y) * N + xc] = grid.get(Location(xc, y, z));
        }
        return strip;
    }

    // Remove boundary-plane faces pointing through the given gates from a
    // sub-chunk's mesh, then append the freshly emitted gate faces computed on
    // the gen thread. Interior faces whose direction happens to match a gate
    // (e.g. an +X face against an interior air pocket) are untouched — they
    // border the chunk's own blocks, not the neighbor.
    void spliceGateFaces(kc::engine::SubChunk& dst, const kc::engine::SubChunk& slab, uint8_t mask, int N) {
        const int edgeUnits = N * static_cast<int>(kc::engine::ChunkVertex::POS_SCALE); // face plane at N or 0 (quantized)

        auto isGateFace = [mask, edgeUnits](const kc::engine::ChunkVertex& v) -> bool {
            const uint32_t face = v.face();
            // Gate masks use the mesher direction order (2=+Z, 3=-Z,
            // 4=+X, 5=-X), while ChunkVertex stores the FaceDir enum
            // (0=+X, 1=-X, 4=+Z, 5=-Z).
            uint32_t gate = 0;
            switch (face) {
                case 0: gate = 4; break; // PosX
                case 1: gate = 5; break; // NegX
                case 4: gate = 2; break; // PosZ
                case 5: gate = 3; break; // NegZ
                default: return false;
            }
            if (!(mask & (static_cast<uint8_t>(1) << gate))) return false;
            switch (face) {
                case 0: return v.x == static_cast<uint16_t>(edgeUnits); // PosX
                case 1: return v.x == 0;                               // NegX
                case 4: return v.z == static_cast<uint16_t>(edgeUnits); // PosZ
                case 5: return v.z == 0;                               // NegZ
                default: return false;
            }
        };

        std::vector<uint32_t> remap(dst.vertices.size());
        std::vector<kc::engine::ChunkVertex> keep;
        keep.reserve(dst.vertices.size());

        uint32_t next = 0;
        for (size_t i = 0; i < dst.vertices.size(); ++i) {
            if (isGateFace(dst.vertices[i])) continue;
            remap[i] = next++;
            keep.push_back(dst.vertices[i]);
        }

        std::vector<uint16_t> indices;
        indices.reserve(dst.indices.size() + slab.indices.size());
        for (uint16_t idx : dst.indices) {
            if (isGateFace(dst.vertices[idx])) continue;
            indices.push_back(static_cast<uint16_t>(remap[idx]));
        }
        uint32_t base = next;
        for (uint16_t idx : slab.indices)
            indices.push_back(static_cast<uint16_t>(base + idx));

        dst.vertices = std::move(keep);
        dst.vertices.insert(dst.vertices.end(), slab.vertices.begin(), slab.vertices.end());
        dst.indices = std::move(indices);

        // The transparent stream (water/glass) gets the same gate treatment:
        // drop faces pointing through the changed border, then re-append the
        // freshly emitted transparent gate faces.
        auto spliceStream = [&](std::vector<kc::engine::ChunkVertex>& dstVerts,
                                std::vector<uint16_t>& dstInds,
                                const std::vector<kc::engine::ChunkVertex>& slabVerts,
                                const std::vector<uint16_t>& slabInds)
        {
            std::vector<uint32_t> rmap(dstVerts.size());
            std::vector<kc::engine::ChunkVertex> k;
            k.reserve(dstVerts.size());

            uint32_t nxt = 0;
            for (size_t i = 0; i < dstVerts.size(); ++i) {
                if (isGateFace(dstVerts[i])) continue;
                rmap[i] = nxt++;
                k.push_back(dstVerts[i]);
            }

            std::vector<uint16_t> inds;
            inds.reserve(dstInds.size() + slabInds.size());
            for (uint16_t idx : dstInds) {
                if (isGateFace(dstVerts[idx])) continue;
                inds.push_back(static_cast<uint16_t>(rmap[idx]));
            }
            uint32_t b2 = nxt;
            for (uint16_t idx : slabInds)
                inds.push_back(static_cast<uint16_t>(b2 + idx));

            dstVerts = std::move(k);
            dstVerts.insert(dstVerts.end(), slabVerts.begin(), slabVerts.end());
            dstInds = std::move(inds);
        };

        spliceStream(dst.transparentVertices, dst.transparentIndices,
                     slab.transparentVertices, slab.transparentIndices);

        dst.indexCount = static_cast<uint32_t>(dst.indices.size());
        dst.transparentIndexCount = static_cast<uint32_t>(dst.transparentIndices.size());
    }

    void populateBiomeIdentifiers(kc::engine::BlockGrid& grid, kc::engine::ITerrainGenerator& terrainGen, int gridX, int gridZ, int chunkSize) {
        const size_t columnCount = static_cast<size_t>(chunkSize) * chunkSize;
        const auto& existing = grid.getBiomeIdentifiers();
        if (existing.size() == columnCount && std::all_of(existing.begin(), existing.end(), [](const std::string& id) { return !id.empty(); }))
            return;

        std::vector<std::string> identifiers;
        identifiers.reserve(columnCount);
        for (int z = 0; z < chunkSize; ++z) {
            for (int x = 0; x < chunkSize; ++x) {
                const int worldX = gridX * chunkSize + x;
                const int worldZ = gridZ * chunkSize + z;
                const kc::engine::Biome* biome = terrainGen.getBiomeAt(worldX, worldZ);
                if (!biome)
                    throw std::runtime_error("Terrain generator returned no biome for a chunk column");
                const std::string& name = biome->getName();

                if (name.empty())
                    throw std::runtime_error("Terrain generator did not provide a biome name for a chunk column");
                identifiers.push_back(name);
            }
        }
        grid.setBiomeIdentifiers(std::move(identifiers));
    }

} // namespace

namespace kc::engine {

    World::World(ITerrainGenerator& terrainGen, const WorldMetadata& metadata, WorldStartMode mode) :
    terrainGen_(terrainGen), chunkSize_(RendererSettings::get().chunkSize), height_(RendererSettings::get().worldHeight),
    minY_(RendererSettings::get().minY), metadata_(metadata),
    player_(*this, Runtime::get().inputThread->getInputSystem(),
                      Runtime::get().kingscraft->getActionRouter()) {

        // Start the generator before any worker can queue a chunk. This is the
        // only place the generator is seeded; its constructor is inert.
        terrainGen_.initialize(metadata_);

        player_.init();

        if (mode == WorldStartMode::Loaded) {
            player_.setSpawn(metadata_.spawnPos);
            player_.restore(metadata_.playerPos, metadata_.yaw, metadata_.pitch, false);
        } else {
            player_.beginNewWorld(terrainGen_, metadata_);
            metadata_.spawnPos = player_.getSpawn();
            metadata_.playerPos = metadata_.spawnPos;
        }

        noiseDones_.reserve(GEN_WORKERS);

        for (int i = 0; i < GEN_WORKERS; ++i) {
            noiseDones_.push_back(WorkerPool::get().startWorker([this]() { noiseThreadFunc(); }));
        }

        meshDone_ = WorkerPool::get().startWorker([this]() { meshThreadFunc(); });

        prefetchDone_ = WorkerPool::get().startWorker([this]() { prefetchThreadFunc(); });

        throughputLogMicros_.store(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count()), std::memory_order_relaxed);
    }

    World::~World() {
        noiseRunning_ = false;
        meshRunning_ = false;
        prefetchRunning_ = false;
        noiseCV_.notify_all();
        meshCV_.notify_all();
        prefetchCV_.notify_all();
        if (meshDone_.valid()) meshDone_.wait();
        if (prefetchDone_.valid()) prefetchDone_.wait();
        for (auto& done : noiseDones_) if (done.valid()) done.wait();

        const PlayerState& state = player_.getState();
        metadata_.spawnPos = state.spawnPos;
        metadata_.playerPos = state.bodyPos;
        metadata_.yaw = state.yaw;
        metadata_.pitch = state.pitch;

        // TODO: Using IO Sequentially isn't a great idea
        IO::Get().getBuiltinTemplates().getWorldMetadataTemplate().stageSave(metadata_);

        // Save the overlay: by default only chunks whose blocks were edited
        // this session. Unedited chunks regenerate from the seed and need no
        // disk copy. With the debug switch on, every loaded chunk is saved so
        // the explored area can be dumped for offline terrain analysis. IO
        // flushes each changed region file once.
        {
            std::lock_guard<std::mutex> lock(cacheMutex_);
            auto& regions = IO::Get().getBuiltinTemplates().getRegionTemplate();
            bool saveAll = saveAllChunks_.load(std::memory_order_relaxed);
            for (const auto& [key, data] : blockCache_) {
                if (!saveAll && !unsavedChunks_.count(key)) continue;
                if (!data) continue;
                int gx = chunkKeyX(key);
                int gz = chunkKeyZ(key);
                regions.queueSave(gx, gz, data->toVector(), data->getBiomeIdentifiers());
            }
        }

        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            pendingGen_.clear();
            toMesh_.clear();
            completedGen_.clear();
            pendingRequests_.clear();
            remeshQueue_.clear();
            remeshGates_.clear();
            completedGateRemesh_.clear();
            editQueue_.clear();
            editMasks_.clear();
            completedEdits_.clear();
        }
        for (auto& bucket : pendingCleanup_) {
            bucket.clear();
        }

        // Release GPU residency and publish an unload notification for every
        // resident chunk before chunks_ is destroyed with the object.
        // unloadChunk() is not used here: the metadata/region saves above
        // already covered this session, and it would mutate containers while
        // iterating.
        for (const auto& [key, chunk] : chunks_) {
            (void)chunk;
            const int gx = chunkKeyX(key);
            const int gz = chunkKeyZ(key);

            MessageBus::Get().send(ThreadName::Renderer, [key]() {
                Runtime::get().renderThread->getChunkUploader().unload(key);
            });

            EventManager::get().callEvent<ChunkUnloadedEvent>(Location{gx, gz});
        }
    }

    int World::worldToGrid(float worldCoord, int chunkSize) {
        return static_cast<int>(std::floor(worldCoord / chunkSize));
    }

    bool World::isChunkLoaded(int gridX, int gridZ) const {
        return chunks_.find(makeChunkKey(gridX, gridZ)) != chunks_.end();
    }

    Chunk* World::getChunk(int gridX, int gridZ) {
        auto it = chunks_.find(makeChunkKey(gridX, gridZ));
        return (it != chunks_.end()) ? it->second.get() : nullptr;
    }

    const Chunk* World::getChunk(int gridX, int gridZ) const {
        auto it = chunks_.find(makeChunkKey(gridX, gridZ));
        return (it != chunks_.end()) ? it->second.get() : nullptr;
    }

    bool World::setBlock(int worldX, int worldY, int worldZ, const Block& block) {
        if (worldY < minY_ || worldY >= minY_ + height_) return false;
        int gx = worldToGrid(static_cast<float>(worldX), chunkSize_);
        int gz = worldToGrid(static_cast<float>(worldZ), chunkSize_);
        Chunk* chunk = getChunk(gx, gz);
        if (!chunk) return false;
        int lx = worldX - gx * chunkSize_;
        int lz = worldZ - gz * chunkSize_;

        const Block* previous = getBlock(worldX, worldY, worldZ);
        // OCEAN_FLOOR is the only heightmap value the occlusion pass samples.
        // Snapshot it before the edit so a change below the floor top (or a
        // liquid-only edit) does not invalidate the whole occlusion cache.
        const int previousFloorTop = chunk->getOceanFloorTopY(lx, lz);

        // Local Y, same as the read above -- see the note in getBlock().
        chunk->setBlock(Location(lx, worldY - minY_, lz), block);
        const int currentFloorTop = chunk->getOceanFloorTopY(lx, lz);

        // chunk->setBlock copy-on-writes to a fresh buffer; point the cache at
        // the same handle so cache and live chunk always share one grid.
        {
            std::lock_guard<std::mutex> lock(cacheMutex_);
            blockCache_[makeChunkKey(gx, gz)] = chunk->getBlockGrid();
            unsavedChunks_.insert(makeChunkKey(gx, gz));
            if (previousFloorTop != currentFloorTop)
                ++occlusionGen_[makeChunkKey(gx, gz)];
        }

        if (lx == 0) queueGateRemesh(gx - 1, gz, 4);              // -X neighbor: re-cut its +X face
        else if (lx == chunkSize_ - 1) queueGateRemesh(gx + 1, gz, 5);   // +X neighbor: re-cut its -X face
        if (lz == 0) queueGateRemesh(gx, gz - 1, 2);                // -Z neighbor: re-cut its +Z face
        else if (lz == chunkSize_ - 1) queueGateRemesh(gx, gz + 1, 3); // +Z neighbor: re-cut its -Z face

        // Observers may react to the completed mutation; gameplay logic does
        // not depend on event handlers for the world update above.
        EventManager::get().callEvent<BlockChangedEvent>(Location{worldX, worldY, worldZ},
            previous, &block);

        mutationGen_.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    uint64_t World::getChunkOcclusionGen(int gridX, int gridZ) const {
        std::lock_guard<std::mutex> lock(cacheMutex_);
        auto it = occlusionGen_.find(makeChunkKey(gridX, gridZ));
        return (it != occlusionGen_.end()) ? it->second : 0;
    }

    const Block* World::getBlock(int worldX, int worldY, int worldZ) const {
        if (worldY < minY_ || worldY >= minY_ + height_) return nullptr;
        int gx = worldToGrid(static_cast<float>(worldX), chunkSize_);
        int gz = worldToGrid(static_cast<float>(worldZ), chunkSize_);
        auto it = chunks_.find(makeChunkKey(gx, gz));
        if (it == chunks_.end()) return nullptr;
        int lx = worldX - gx * chunkSize_;
        int lz = worldZ - gz * chunkSize_;
        return it->second->getBlock(Location(lx, worldY - minY_, lz));
    }

    int World::getSurfaceHeight(int worldX, int worldZ) const {
        int gx = worldToGrid(static_cast<float>(worldX), chunkSize_);
        int gz = worldToGrid(static_cast<float>(worldZ), chunkSize_);
        const Chunk* chunk = getChunk(gx, gz);
        if (!chunk) return UNLOADED_SURFACE;
        int lx = worldX - gx * chunkSize_;
        int lz = worldZ - gz * chunkSize_;
        // OCEAN_FLOOR, not MOTION_BLOCKING. Liquids are not collidable in this
        // engine, so a spawn height that accepted them put the player on top of
        // the water column with nothing under their feet: they fell through it,
        // and the depenetration pass in CollisionSystem::moveEntity fought the
        // fall every tick, which reads as the camera drifting on its own. The
        // same empty ground also meant `grounded` never became true, so the
        // double-tap that arms fly mode could never be reached.
        //
        // Vanilla reports the water surface here and pairs it with water physics
        // (buoyancy and drag) so the player floats instead of falling. Those are
        // not implemented, so this reports the seabed to keep spawning playable.
        return chunk->localToWorldY(chunk->getOceanFloorTopY(lx, lz));
    }

    const Biome* World::getBiomeAt(int worldX, int worldZ) const {
        const int gx = worldToGrid(static_cast<float>(worldX), chunkSize_);
        const int gz = worldToGrid(static_cast<float>(worldZ), chunkSize_);
        const int lx = worldX - gx * chunkSize_;
        const int lz = worldZ - gz * chunkSize_;
        std::string identifier;

        if (const Chunk* chunk = getChunk(gx, gz)) {
            const auto grid = chunk->getBlockGrid();
            if (grid) {
                const auto& biomes = grid->getBiomeIdentifiers();
                const std::size_t index = static_cast<std::size_t>(lz) * chunkSize_ + lx;
                if (index < biomes.size()) identifier = biomes[index];
            }
        } else {
            const ChunkData data = IO::Get().getBuiltinTemplates().getRegionTemplate().load(gx, gz);
            const std::size_t index = static_cast<std::size_t>(lz) * chunkSize_ + lx;
            if (index < data.biomeIdentifiers.size()) identifier = data.biomeIdentifiers[index];
        }

        if (!identifier.empty()) {
            const Biome* biome = Biomes::GRASSLANDS;
            if (biome && identifier == biome->getName()) return biome;
            biome = Biomes::FOREST;
            if (biome && identifier == biome->getName()) return biome;
            biome = Biomes::DESERT;
            if (biome && identifier == biome->getName()) return biome;
            biome = Biomes::MOUNTAINS;
            if (biome && identifier == biome->getName()) return biome;
            biome = Biomes::OCEAN;
            if (biome && identifier == biome->getName()) return biome;
            biome = Biomes::RIVER;
            if (biome && identifier == biome->getName()) return biome;
            biome = Biomes::BEACH;
            if (biome && identifier == biome->getName()) return biome;
            throw std::runtime_error("Chunk data references an unknown biome name: " + identifier);
        }
        return terrainGen_.getBiomeAt(worldX, worldZ);
    }

    void World::remeshDirtyChunks() {
        // Block edits are now rebuilt on the mesher thread: collect the
        // affected subchunks per dirty chunk and hand the mesher a task. The
        // heavy geometry work no longer runs on the game thread. Coalesces
        // repeated edits to the same chunk before the mesher picks it up.
        std::lock_guard<std::mutex> lock(queueMutex_);
        for (auto& [key, chunk] : chunks_) {
            if (!chunk->isRemeshNeeded()) continue;

            SubChunkMask mask;
            size_t i = 0;
            for (auto& sub : chunk->getSubChunks()) {
                if (sub.meshNeeded) mask.set(i);
                ++i;
            }
            if (mask.empty()) continue;

            auto it = editMasks_.find(key);
            if (it != editMasks_.end()) {
                it->second.merge(mask);   // already queued: accumulate
                continue;
            }
            editMasks_[key] = mask;
            editQueue_.push_back(key);
            meshCV_.notify_one();
        }
    }

    void World::loadChunkSync(int gridX, int gridZ) {
        if (isChunkLoaded(gridX, gridZ)) return;

        int N = chunkSize_;
        int h = height_;

        ChunkData chunkData = IO::Get().getBuiltinTemplates().getRegionTemplate().load(gridX, gridZ);
        BlockGridPtr handle;
        if (chunkData.blocks.empty()) {
            auto g3 = terrainGen_.generateBlocksGrid(gridX, gridZ, N, h);
            if (g3) handle = std::move(g3);
            else handle = BlockGrid::fromVector(
                terrainGen_.generateBlocks(gridX, gridZ, N, h), N, h);
        } else {
            handle = BlockGrid::fromVector(chunkData.blocks, N, h, chunkData.biomeIdentifiers);
        }
        if (chunkData.blocks.empty()) populateBiomeIdentifiers(*handle, terrainGen_, gridX, gridZ, N);
        {
            std::lock_guard<std::mutex> lock(cacheMutex_);
            blockCache_[makeChunkKey(gridX, gridZ)] = handle;
        }

        std::vector<const Block*> edgePosX, edgeNegX, edgePosZ, edgeNegZ;
        const std::vector<const Block*>* pEdgePosX = nullptr;
        const std::vector<const Block*>* pEdgeNegX = nullptr;
        const std::vector<const Block*>* pEdgePosZ = nullptr;
        const std::vector<const Block*>* pEdgeNegZ = nullptr;
        {
            std::lock_guard<std::mutex> lock(cacheMutex_);
            auto it = blockCache_.find(makeChunkKey(gridX + 1, gridZ));
            if (it != blockCache_.end() && it->second) { edgePosX = extractEdgeStrip(*it->second, N, h, 0); pEdgePosX = &edgePosX; }
            it = blockCache_.find(makeChunkKey(gridX - 1, gridZ));
            if (it != blockCache_.end() && it->second) { edgeNegX = extractEdgeStrip(*it->second, N, h, 1); pEdgeNegX = &edgeNegX; }
            it = blockCache_.find(makeChunkKey(gridX, gridZ + 1));
            if (it != blockCache_.end() && it->second) { edgePosZ = extractEdgeStrip(*it->second, N, h, 2); pEdgePosZ = &edgePosZ; }
            it = blockCache_.find(makeChunkKey(gridX, gridZ - 1));
            if (it != blockCache_.end() && it->second) { edgeNegZ = extractEdgeStrip(*it->second, N, h, 3); pEdgeNegZ = &edgeNegZ; }
        }

        auto chunk = std::make_unique<Chunk>(glm::ivec2(gridX, gridZ), N, 1.0f, h);
        chunk->setBlockData(handle, N, h);
        if (auto blockGrid = chunk->getBlockGrid()) {
            std::unique_ptr<MeshChunkData> meshData;
            for (size_t i = 0; i < chunk->getSubChunks().size(); ++i) {
                if (!chunk->isSubChunkOccupied(i)) continue;
                auto& sub = chunk->getSubChunks()[i];
                if (!meshData) {
                    meshData = std::make_unique<MeshChunkData>(
                        *blockGrid, N, h, pEdgePosX, pEdgeNegX, pEdgePosZ, pEdgeNegZ);
                }
                ChunkMesher::generateSubChunk(sub, *meshData, sub.yBase);
            }
        }
        chunk->upload();

        chunks_[makeChunkKey(gridX, gridZ)] = std::move(chunk);
        chunkCacheDirty_ = true;
        mutationGen_.fetch_add(1, std::memory_order_relaxed);

        // Notification only: installing the chunk and updating world state
        // above is complete regardless of event listeners.
        EventManager::get().callEvent<ChunkLoadedEvent>(Location{gridX, gridZ});
        // Synchronous spawn chunks are loaded one at a time. Re-cull already
        // loaded neighbors just as the async completion path does, or their
        // transparent boundary faces remain in the mesh from before this
        // chunk existed.
        markNeighborsForBorder(gridX, gridZ);
    }

    void World::unloadChunk(int gridX, int gridZ) {
        uint64_t key = makeChunkKey(gridX, gridZ);  // compute once

        // Stage the chunk for saving ONLY if its blocks were edited since load,
        // or every loaded chunk while the debug switch is on. Unedited chunks
        // regenerate from the seed and never touch disk, so a chunk present in
        // a region file always means "differs from seed" (or "debug dump").
        {
            std::lock_guard<std::mutex> lock(cacheMutex_);
            auto cacheIt = blockCache_.find(key);
            bool saveAll = saveAllChunks_.load(std::memory_order_relaxed);
            if (cacheIt != blockCache_.end() && cacheIt->second && (saveAll || unsavedChunks_.count(key))) {
                IO::Get().getBuiltinTemplates().getRegionTemplate().queueSave(
                    gridX, gridZ, cacheIt->second->toVector(), cacheIt->second->getBiomeIdentifiers());
            }
            unsavedChunks_.erase(key);
        }

        auto it = chunks_.find(key);
        if (it == chunks_.end()) return;

        int idx = static_cast<int>(frameCount_ % pendingCleanup_.size());
        pendingCleanup_[idx].push_back(std::move(it->second));
        chunks_.erase(it);

        // Signal render thread to defer GPU cleanup
        MessageBus::Get().send(ThreadName::Renderer, [key]() {
            Runtime::get().renderThread->getChunkUploader().unload(key);
        });

        {
            std::lock_guard<std::mutex> lock(cacheMutex_);
            blockCache_.erase(key);
        }
        chunkCacheDirty_ = true;
        mutationGen_.fetch_add(1, std::memory_order_relaxed);

        // Notification only: the chunk has already been removed from the live
        // world; listeners are not responsible for lifecycle work.
        EventManager::get().callEvent<ChunkUnloadedEvent>(Location{gridX, gridZ});

        // Neighbors lose this chunk's opaque border — mark them so their
        // faces toward it are re-emitted on the gen thread.
        markNeighborsForBorder(gridX, gridZ);
    }

    void World::dumpLoadedChunks() {
        // Same shape as the shutdown dump: stage every in-memory grid so the
        // RegionTemplate can flush it in one write per region. Called from the
        // F5 handler so the area still in view is captured immediately instead
        // of only when it streams out.
        std::lock_guard<std::mutex> lock(cacheMutex_);
        auto& regions = IO::Get().getBuiltinTemplates().getRegionTemplate();
        for (const auto& [key, data] : blockCache_) {
            if (!data) continue;
            int gx = chunkKeyX(key);
            int gz = chunkKeyZ(key);
            regions.queueSave(gx, gz, data->toVector(), data->getBiomeIdentifiers());
        }
    }

    void World::flushPendingCleanup() {
        if (frameCount_ >= CLEANUP_DELAY) {
            int clearIdx = static_cast<int>((frameCount_ - CLEANUP_DELAY) % pendingCleanup_.size());
            pendingCleanup_[clearIdx].clear();
        }
        ++frameCount_;
    }

    // Noise thread: block resolution only. Disk IO / noise generation fills
    // blockCache_, then the chunk key is handed to the mesher thread.
    void World::noiseThreadFunc() {
        while (noiseRunning_) {
            std::pair<int, int> task;
            {
                std::unique_lock<std::mutex> lock(queueMutex_);
                if (!noiseCV_.wait_for(lock, std::chrono::milliseconds(50),
                    [this]() { return !pendingGen_.empty() || !noiseRunning_; })) {
                    continue;
                }
                if (!noiseRunning_) break;
                task = pendingGen_.front();
                pendingGen_.pop_front();
            }

            int gx = task.first;
            int gz = task.second;

            // A prefetched grid (Phase 3) already holds exactly what the disk
            // load or the seed would produce, so consume it instead of redoing
            // the work. Miss -> normal load/generate path.
            BlockGridPtr prefetched = takePrefetched(makeChunkKey(gx, gz));
            if (prefetched) {
                std::lock_guard<std::mutex> lock(cacheMutex_);
                blockCache_[makeChunkKey(gx, gz)] = prefetched;
            } else {
                // TODO: Using IO Sequentially isn't a great idea
                ChunkData chunkData = IO::Get().getBuiltinTemplates().getRegionTemplate().load(gx, gz);
                if (chunkData.blocks.empty()) {
                    // Deterministic regeneration from the hardcoded seed. Not
                    // written back to disk — a chunk on disk means it was edited.
                    auto genGrid = terrainGen_.generateBlocksGrid(gx, gz, chunkSize_, height_);
                    if (!genGrid) {
                        auto genVec = terrainGen_.generateBlocks(gx, gz, chunkSize_, height_);
                        genGrid = BlockGrid::fromVector(genVec, chunkSize_, height_);
                    }
                    populateBiomeIdentifiers(*genGrid, terrainGen_, gx, gz, chunkSize_);
                    std::lock_guard<std::mutex> lock(cacheMutex_);
                    blockCache_[makeChunkKey(gx, gz)] = genGrid;
                    {
                        std::lock_guard<std::mutex> lock(queueMutex_);
                        toMesh_.push_back(makeChunkKey(gx, gz));
                    }
                    genChunksDone_.fetch_add(1, std::memory_order_relaxed);
                    meshCV_.notify_one();
                    logThroughput();
                    continue;
                }

                auto loadedGrid = BlockGrid::fromVector(
                    chunkData.blocks, chunkSize_, height_, chunkData.biomeIdentifiers);
                std::lock_guard<std::mutex> lock(cacheMutex_);
                blockCache_[makeChunkKey(gx, gz)] = std::move(loadedGrid);
            }

            {
                std::lock_guard<std::mutex> lock(queueMutex_);
                toMesh_.push_back(makeChunkKey(gx, gz));
            }
            genChunksDone_.fetch_add(1, std::memory_order_relaxed);
            meshCV_.notify_one();
            logThroughput();
        }
    }

    // Refreshes the streaming throughput snapshots used by diagnostics.
    void World::logThroughput() {
        using namespace std::chrono;
        static constexpr uint64_t windowMicros = 2'000'000;   // 2 seconds

        const uint64_t nowUs = (uint64_t)duration_cast<microseconds>(
            steady_clock::now().time_since_epoch()).count();

        // Whichever thread gets here first in a window does the logging and
        // pushes the window forward; the others just return. That keeps the
        // output to one line per window instead of one line per worker.
        uint64_t lastUs = throughputLogMicros_.load(std::memory_order_relaxed);
        if (nowUs < lastUs + windowMicros) return;
        if (!throughputLogMicros_.compare_exchange_strong(
                lastUs, nowUs, std::memory_order_relaxed))
            return;

        const double seconds = (double)(nowUs - lastUs) / 1e6;
        if (seconds < 0.25) return;   // first call: not a real interval yet

        const uint64_t gen = genChunksDone_.load(std::memory_order_relaxed);
        const uint64_t mesh = meshChunksDone_.load(std::memory_order_relaxed);

        // Keep the per-window snapshots current so the counters remain usable
        // for future diagnostics.
        auto& regions = IO::Get().getBuiltinTemplates().getRegionTemplate();
        const uint64_t loads = regions.getLoadCalls();
        const uint64_t lockWaitNs = regions.getLoadLockWaitNs();

        lastGenCount_ = gen;
        lastMeshCount_ = mesh;
        lastRegionLoads_ = loads;
        lastRegionLockWaitNs_ = lockWaitNs;
    }

    // Mesher thread: owns every meshing task. User block-edit rebuilds first
    // (only 1-3 subchunks, must feel instant — a streaming backlog must not
    // delay them), then fresh streaming frontier chunks, then border re-culls
    // (lowest priority so seams get re-cut when idle).
    void World::meshThreadFunc() {
        int N = chunkSize_;
        int h = height_;
        int gateRemeshBurst = 0;

        while (meshRunning_) {
            bool isGate = false;
            bool isEdit = false;
            uint64_t key = 0;
            {
                std::unique_lock<std::mutex> lock(queueMutex_);
                if (!meshCV_.wait_for(lock, std::chrono::milliseconds(50),
                    [this]() { return !toMesh_.empty() || !editQueue_.empty() || !remeshQueue_.empty() || !meshRunning_; })) {
                    continue;
                }
                if (!meshRunning_) break;
                if (!editQueue_.empty()) {           // user block edits first (tiny, must be instant)
                    key = editQueue_.front();
                    editQueue_.pop_front();
                    isEdit = true;
                } else if (!remeshQueue_.empty() &&
                           (toMesh_.empty() || gateRemeshBurst < 3)) {
                    // Clear newly exposed chunk seams promptly, but let one
                    // fresh chunk mesh through after each short remesh burst.
                    key = remeshQueue_.front();
                    remeshQueue_.pop_front();
                    isGate = true;
                    ++gateRemeshBurst;
                } else if (!toMesh_.empty()) {
                    key = toMesh_.front();
                    toMesh_.pop_front();
                    gateRemeshBurst = 0;
                } else {
                    continue;                        // spurious wake
                }
            }

            int gx = chunkKeyX(key);
            int gz = chunkKeyZ(key);

            if (isEdit) {
                SubChunkMask mask;
                {
                    std::lock_guard<std::mutex> lock(queueMutex_);
                    auto it = editMasks_.find(key);
                    if (it == editMasks_.end()) continue;  // cancelled by unload cleanup
                    mask = it->second;
                    editMasks_.erase(it);
                }

                BlockGridPtr blockData;
                {
                    std::lock_guard<std::mutex> lock(cacheMutex_);
                    auto it = blockCache_.find(key);
                    if (it == blockCache_.end()) continue;  // chunk unloaded before it ran
                    blockData = it->second;
                }

                std::vector<const Block*> strip[4];
                const std::vector<const Block*>* edges[4] = {};
                {
                    // Grab the four neighbour pointers under the lock, then do the
                    // copying outside it. extractEdgeStrip pulls a 16x384 strip
                    // per neighbour, so holding cacheMutex_ across all four kept
                    // the lock busy for long enough to stall every chunk
                    // generator trying to publish its result.
                    constexpr int edx[4] = {1, -1, 0, 0};
                    constexpr int edz[4] = {0, 0, 1, -1};
                    BlockGridPtr neighbour[4];
                    {
                        std::lock_guard<std::mutex> lock(cacheMutex_);
                        for (int e = 0; e < 4; ++e) {
                            auto it = blockCache_.find(makeChunkKey(gx + edx[e], gz + edz[e]));
                            neighbour[e] = (it != blockCache_.end() && it->second) ? it->second : nullptr;
                        }
                    }
                    for (int e = 0; e < 4; ++e) {
                        if (neighbour[e]) {
                            strip[e] = extractEdgeStrip(*neighbour[e], N, h, e);
                            edges[e] = &strip[e];
                        }
                    }
                }

                int subCount = (h + static_cast<int>(SUBCHUNK_H) - 1) / static_cast<int>(SUBCHUNK_H);
                ChunkEditResult result;
                result.gx = gx;
                result.gz = gz;
                result.mask = mask;
                result.subs.reserve(static_cast<size_t>(subCount));
                std::unique_ptr<MeshChunkData> meshData;
                if (blockData && !mask.empty()) {
                    meshData = std::make_unique<MeshChunkData>(
                        *blockData, N, h, edges[0], edges[1], edges[2], edges[3]);
                }
                for (int i = 0; i < subCount; ++i) {
                    if (!mask.test(static_cast<size_t>(i))) continue;
                    SubChunk sub{};
                    sub.yBase = i * static_cast<int>(SUBCHUNK_H);
                    if (meshData) {
                        ChunkMesher::generateSubChunk(sub, *meshData, sub.yBase);
                    }
                    sub.indexCount = static_cast<uint32_t>(sub.indices.size());
                    result.subs.push_back(std::move(sub));
                }

                {
                    std::lock_guard<std::mutex> lock(queueMutex_);
                    completedEdits_.push_back(std::move(result));
                }
                continue;
            }

            if (isGate) {
                uint8_t mask = 0;
                {
                    std::lock_guard<std::mutex> lock(queueMutex_);
                    auto it = remeshGates_.find(key);
                    if (it == remeshGates_.end()) continue;  // cancelled by unload cleanup
                    mask = it->second;
                    remeshGates_.erase(it);
                }

                BlockGridPtr blockData;
                {
                    std::lock_guard<std::mutex> lock(cacheMutex_);
                    auto it = blockCache_.find(key);
                    if (it == blockCache_.end()) continue;  // chunk unloaded before it ran
                    blockData = it->second;
                }

                // Only re-emit faces looking through the changed gate(s): one
                // boundary plane per sub-chunk, instead of re-meshing all 25.
                int subCount = (h + static_cast<int>(SUBCHUNK_H) - 1) / static_cast<int>(SUBCHUNK_H);
                GateRemeshResult result;
                result.gx = gx;
                result.gz = gz;
                result.mask = mask;
                result.slabs.reserve(static_cast<size_t>(subCount));

                // gate -> neighbor direction -> mesher edge strip index:
                //   PosX(4) -> +X neighbor          -> edgePosX (dir 0)
                //   NegX(5) -> -X neighbor          -> edgeNegX (dir 1)
                //   PosZ(2) -> +Z neighbor          -> edgePosZ (dir 2)
                //   NegZ(3) -> -Z neighbor          -> edgeNegZ (dir 3)
                std::vector<const Block*> gateStrips[4];
                const std::vector<const Block*>* gateEdges[4] = {};
                if (blockData && mask != 0) {
                    constexpr int edx[4] = {1, -1, 0, 0};
                    constexpr int edz[4] = {0, 0, 1, -1};
                    BlockGridPtr gateNeighbors[4];
                    {
                        std::lock_guard<std::mutex> lock(cacheMutex_);
                        for (int edge = 0; edge < 4; ++edge) {
                            auto it = blockCache_.find(makeChunkKey(gx + edx[edge], gz + edz[edge]));
                            if (it != blockCache_.end()) gateNeighbors[edge] = it->second;
                        }
                    }
                    for (int edge = 0; edge < 4; ++edge) {
                        if (gateNeighbors[edge]) {
                            gateStrips[edge] = extractEdgeStrip(*gateNeighbors[edge], N, h, edge);
                            gateEdges[edge] = &gateStrips[edge];
                        }
                    }
                }
                std::unique_ptr<MeshChunkData> meshData;
                if (blockData && mask != 0) {
                    meshData = std::make_unique<MeshChunkData>(
                        *blockData, N, h, gateEdges[0], gateEdges[1], gateEdges[2], gateEdges[3]);
                }
                for (int si = 0; si < subCount; ++si) {
                    SubChunk slab{};
                    slab.yBase = si * static_cast<int>(SUBCHUNK_H);
                    for (int gate = 2; gate <= 5; ++gate) {
                        if (!(mask & (static_cast<uint8_t>(1) << gate))) continue;

                        if (meshData) {
                            ChunkMesher::emitGateFaces(slab, *meshData, slab.yBase, gate);
                        }
                    }
                    slab.indexCount = static_cast<uint32_t>(slab.indices.size());
                    result.slabs.push_back(std::move(slab));
                }

                {
                    std::lock_guard<std::mutex> lock(queueMutex_);
                    completedGateRemesh_.push_back(std::move(result));
                }
                continue;
            }

            // Fresh chunk mesh.
            BlockGridPtr blockData;
            {
                std::lock_guard<std::mutex> lock(cacheMutex_);
                auto it = blockCache_.find(key);
                if (it == blockCache_.end() || !it->second) continue;   // unloaded before meshing — drop
                blockData = it->second;
            }
            std::vector<const Block*> strip[4];
            const std::vector<const Block*>* edges[4] = {};
            {
                std::lock_guard<std::mutex> lock(cacheMutex_);
                constexpr int edx[4] = {1, -1, 0, 0};
                constexpr int edz[4] = {0, 0, 1, -1};
                for (int e = 0; e < 4; ++e) {
                    auto it = blockCache_.find(makeChunkKey(gx + edx[e], gz + edz[e]));
                    if (it != blockCache_.end() && it->second) {
                        strip[e] = extractEdgeStrip(*it->second, N, h, e);
                        edges[e] = &strip[e];
                    }
                }
            }
            auto tempChunk = std::make_unique<Chunk>(glm::ivec2(gx, gz), N, 1.0f, h);
            tempChunk->setBlockData(blockData, N, h);   // shares the cache grid, no copy

            if (auto grid = tempChunk->getBlockGrid()) {
                std::unique_ptr<MeshChunkData> meshData;
                for (size_t i = 0; i < tempChunk->getSubChunks().size(); ++i) {
                    if (!tempChunk->isSubChunkOccupied(i)) continue;
                    auto& sub = tempChunk->getSubChunks()[i];
                    if (!meshData) {
                        meshData = std::make_unique<MeshChunkData>(
                            *grid, N, h, edges[0], edges[1], edges[2], edges[3]);
                    }
                    ChunkMesher::generateSubChunk(sub, *meshData, sub.yBase);
                }
            }

            ChunkGenResult result;
            result.gx = gx;
            result.gz = gz;
            result.chunk = std::move(tempChunk);
            {
                std::lock_guard<std::mutex> lock(queueMutex_);
                completedGen_.push_back(std::move(result));
            }
            meshChunksDone_.fetch_add(1, std::memory_order_relaxed);
        }
    }

    // Prefetch worker (Phase 3): fills prefetchCache_ with the ring just
    // outside render distance so a chunk crossing into view skips its disk read
    // / generation. Disk wins; the seed only fills what the overlay lacks, so
    // the parked grid is byte-identical to what the normal load path produces.
    // Results are parked here only — this thread never meshes or renders.
    void World::prefetchThreadFunc() {
        while (prefetchRunning_) {
            std::pair<int, int> task;
            {
                std::unique_lock<std::mutex> lock(prefetchMutex_);
                if (!prefetchCV_.wait_for(lock, std::chrono::milliseconds(50),
                        [this]() { return !prefetchQueue_.empty() || !prefetchRunning_; })) {
                    continue;
                }
                if (!prefetchRunning_) break;
                task = prefetchQueue_.front();
                prefetchQueue_.pop_front();
                uint64_t tkey = makeChunkKey(task.first, task.second);
                prefetchLoading_.insert(tkey);
            }

            const int gx = task.first;
            const int gz = task.second;
            const uint64_t key = makeChunkKey(gx, gz);
            // TODO: Using IO Sequentially isn't a great idea
            ChunkData chunkData = IO::Get().getBuiltinTemplates().getRegionTemplate().load(gx, gz);
            BlockGridPtr grid;
            if (!chunkData.blocks.empty()) {
                grid = BlockGrid::fromVector(
                    chunkData.blocks, chunkSize_, height_, chunkData.biomeIdentifiers);
            } else {
                auto g2 = terrainGen_.generateBlocksGrid(gx, gz, chunkSize_, height_);
                if (g2) {
                    grid = g2;
                } else {
                    auto blockIds = terrainGen_.generateBlocks(gx, gz, chunkSize_, height_);
                    grid = BlockGrid::fromVector(blockIds, chunkSize_, height_);
                }
                populateBiomeIdentifiers(*grid, terrainGen_, gx, gz, chunkSize_);
            }

            std::lock_guard<std::mutex> lock(prefetchMutex_);
            prefetchLoading_.erase(key);
            // If the key was removed (claimed/cancelled/evicted), drop the grid.
            if (prefetchKeys_.count(key)) {
                prefetchCache_[key] = grid;
            } else {
                // Discard: either cancelled by a real request or evicted.
            }
        }
    }

    BlockGridPtr World::takePrefetched(uint64_t key) {
        std::lock_guard<std::mutex> lock(prefetchMutex_);
        auto it = prefetchCache_.find(key);
        if (it != prefetchCache_.end()) {
            BlockGridPtr data = std::move(it->second);
            prefetchCache_.erase(it);
            prefetchKeys_.erase(key);
            prefetchHits_.fetch_add(1, std::memory_order_relaxed);
            return data;
        }
        if (prefetchKeys_.count(key)) {
            // Queued or currently loading: cancel the speculative work so it is
            // not duplicated; the caller falls back to the normal load path.
            if (prefetchLoading_.count(key)) {
                prefetchInflightCancels_.fetch_add(1, std::memory_order_relaxed);
            } else {
                prefetchQueuedCancels_.fetch_add(1, std::memory_order_relaxed);
            }
            prefetchKeys_.erase(key);
            // Remove from queue if it is still there.
            for (auto qit = prefetchQueue_.begin(); qit != prefetchQueue_.end();) {
                if (makeChunkKey(qit->first, qit->second) == key) {
                    qit = prefetchQueue_.erase(qit);
                    break;
                } else {
                    ++qit;
                }
            }
            // Note: if it is loading, the worker will drop its result.
        }
        return nullptr;
    }

    void World::processCompletedChunks() {
        std::deque<ChunkGenResult> results;
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            results.swap(completedGen_);
        }

        for (auto& r : results) {
            uint64_t key = makeChunkKey(r.gx, r.gz);
            {
                std::lock_guard<std::mutex> lock(queueMutex_);
                pendingRequests_.erase(key);
            }

            if (chunks_.count(key)) continue;

            r.chunk->upload();
            chunks_[key] = std::move(r.chunk);
            chunkCacheDirty_ = true;

            // Notify observers; neighbor culling remains direct World work.
            EventManager::get().callEvent<ChunkLoadedEvent>(Location{r.gx, r.gz});

            // Border faces of already-loaded neighbors must be re-culled now
            // that this chunk exists. One-way only: we never mark during a
            // re-mesh, so this cannot cascade.
            markNeighborsForBorder(r.gx, r.gz);
        }
    }

    void World::markNeighborsForBorder(int gx, int gz) {
        // The chunk at (gx,gz) appeared or disappeared. Each of its loaded
        // neighbors only needs its faces POINTING INTO that chunk re-evaluated,
        // not a full re-mesh. gate = the neighbor's face direction toward (gx,gz).
        constexpr int ndx[4] = {1, -1, 0, 0};
        constexpr int ndz[4] = {0, 0, 1, -1};
        constexpr int nde[4] = {5, 4, 3, 2};   // -X,+X,-Z,+Z faces toward (gx,gz)
        for (int i = 0; i < 4; ++i) {
            int nx = gx + ndx[i];
            int nz = gz + ndz[i];
            if (!isChunkLoaded(nx, nz)) continue;
            queueGateRemesh(nx, nz, nde[i]);
        }
    }

    void World::queueGateRemesh(int gx, int gz, int gate) {
        if (remeshRequestsThisTick_ >= MAX_REMESH_PER_FRAME) return;
        uint64_t key = makeChunkKey(gx, gz);
        uint8_t bit = static_cast<uint8_t>(1u << gate);
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            if (pendingRequests_.count(key)) return;  // not meshed yet; full build will cover it
            auto it = remeshGates_.find(key);
            if (it != remeshGates_.end()) {
                it->second |= bit;                    // already queued -> accumulate gate
                return;
            }
            remeshGates_[key] = bit;
            remeshQueue_.push_back(key);
        }
        ++remeshRequestsThisTick_;
        meshCV_.notify_one();   // gate re-culls are mesher-thread work
    }

    void World::processGateRemeshResults() {
        std::deque<GateRemeshResult> results;
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            // Applying a gate result rebuilds and hashes the chunk's combined
            // CPU mesh. Bound that work per tick so a burst of border fixes
            // cannot turn into a game-thread hitch.
            constexpr size_t MAX_GATE_RESULTS_PER_TICK = 4;
            const size_t count = std::min(MAX_GATE_RESULTS_PER_TICK, completedGateRemesh_.size());
            for (size_t i = 0; i < count; ++i) {
                results.push_back(std::move(completedGateRemesh_.front()));
                completedGateRemesh_.pop_front();
            }
        }

        for (auto& r : results) {
            auto it = chunks_.find(makeChunkKey(r.gx, r.gz));
            if (it == chunks_.end()) continue;   // unloaded before the re-mesh finished

            Chunk* existing = it->second.get();
            auto& dst = existing->getSubChunks();
            auto& src = r.slabs;
            if (dst.size() != src.size()) continue;

            for (size_t i = 0; i < dst.size(); ++i) {
                spliceGateFaces(dst[i], src[i], r.mask, chunkSize_);
            }

            // Upload skips GPU work when the merged geometry hash is unchanged.
            existing->upload();
        }
    }

    void World::processEditResults() {
        std::deque<ChunkEditResult> results;
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            results.swap(completedEdits_);
        }

        for (auto& r : results) {
            auto it = chunks_.find(makeChunkKey(r.gx, r.gz));
            if (it == chunks_.end()) continue;   // unloaded before the rebuild finished

            Chunk* existing = it->second.get();
            auto& dst = existing->getSubChunks();
            size_t k = 0;
            for (size_t i = 0; i < dst.size() && k < r.subs.size(); ++i) {
                if (r.mask.test(i)) {
                    dst[i] = std::move(r.subs[k++]);
                }
            }

            // Upload skips GPU work when the merged geometry hash is unchanged.
            existing->upload();
        }
    }

    void World::tick(double dt) {
        remeshRequestsThisTick_ = 0;

        float cameraX = player_.getCamera().getPosition().x;
        float cameraZ = player_.getCamera().getPosition().z;
        int renderDistance = RendererSettings::get().renderDistance;

        int centerX = worldToGrid(cameraX, chunkSize_);
        int centerZ = worldToGrid(cameraZ, chunkSize_);

        // Unload chunks outside render distance
        std::vector<uint64_t> toUnload;
        for (auto& [key, chunk] : chunks_) {
            int gx = chunkKeyX(key);
            int gz = chunkKeyZ(key);
            if (std::abs(gx - centerX) > renderDistance ||
                std::abs(gz - centerZ) > renderDistance) {
                toUnload.push_back(key);
            }
        }
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            for (uint64_t key : toUnload) {
                pendingRequests_.erase(key);
                remeshGates_.erase(key);
                editMasks_.erase(key);
                // Drop stale queued work instead of generating a chunk that is
                // immediately unloaded again.
                for (auto it = pendingGen_.begin(); it != pendingGen_.end();) {
                    if (makeChunkKey(it->first, it->second) == key) it = pendingGen_.erase(it);
                    else ++it;
                }
                for (auto it = remeshQueue_.begin(); it != remeshQueue_.end();) {
                    if (*it == key) it = remeshQueue_.erase(it);
                    else ++it;
                }
                for (auto it = editQueue_.begin(); it != editQueue_.end();) {
                    if (*it == key) it = editQueue_.erase(it);
                    else ++it;
                }
            }
        }
        for (uint64_t key : toUnload) {
            int gx = chunkKeyX(key);
            int gz = chunkKeyZ(key);
            unloadChunk(gx, gz);
        }

        // Phase 3: drop parked/queued prefetch grids that have drifted outside
        // the prefetch ring (or past the cache cap) so the set tracks the
        // current center instead of growing. The worker re-checks membership
        // before parking, so a grid caught mid-load is simply discarded.
        {
            std::lock_guard<std::mutex> plock(prefetchMutex_);
            const int pr = renderDistance + 1;
            for (auto it = prefetchKeys_.begin(); it != prefetchKeys_.end();) {
                int gx = chunkKeyX(*it);
                int gz = chunkKeyZ(*it);
                if (std::abs(gx - centerX) > pr || std::abs(gz - centerZ) > pr) {
                    prefetchCache_.erase(*it);
                    it = prefetchKeys_.erase(it);
                } else {
                    ++it;
                }
            }

            const int cap = RendererSettings::get().prefetchCacheLimit;
            if (cap > 0 && static_cast<int>(prefetchKeys_.size()) > cap) {
                auto dist = [centerX, centerZ](uint64_t k) {
                    int gx = chunkKeyX(k);
                    int gz = chunkKeyZ(k);
                    return std::max(std::abs(gx - centerX), std::abs(gz - centerZ));
                };
                std::vector<uint64_t> keys(prefetchKeys_.begin(), prefetchKeys_.end());
                std::sort(keys.begin(), keys.end(),
                    [&dist](uint64_t a, uint64_t b) { return dist(a) > dist(b); });
                for (uint64_t k : keys) {
                    if (static_cast<int>(prefetchKeys_.size()) <= cap) break;
                    prefetchCache_.erase(k);
                    prefetchKeys_.erase(k);
                }
            }
            // Purge queued entries that were cancelled/evicted.
            for (auto it = prefetchQueue_.begin(); it != prefetchQueue_.end();) {
                uint64_t kq = makeChunkKey(it->first, it->second);
                if (!prefetchKeys_.count(kq)) it = prefetchQueue_.erase(it);
                else ++it;
            }
        }

        // Load center 3x3 chunks synchronously on first update
        if (chunks_.empty()) {
            for (int gz = centerZ - HIGH_PRIO_RADIUS; gz <= centerZ + HIGH_PRIO_RADIUS; ++gz) {
                for (int gx = centerX - HIGH_PRIO_RADIUS; gx <= centerX + HIGH_PRIO_RADIUS; ++gx) {
                    loadChunkSync(gx, gz);
                }
            }
            hasCenter_ = true;
            lastCenterX_ = centerX;
            lastCenterZ_ = centerZ;
        }
        // Keep the camera chunk solid: re-sync it when the player crosses a
        // chunk boundary, otherwise the async ring may not have built it yet
        // and the player falls through the world.
        else if (centerX != lastCenterX_ || centerZ != lastCenterZ_) {
            if (!isChunkLoaded(centerX, centerZ)) {
                loadChunkSync(centerX, centerZ);
            }
            lastCenterX_ = centerX;
            lastCenterZ_ = centerZ;
        }

        // Queue async loads in expanding rings (closest to player first)
        int queued = 0;

        // Track a smoothed horizontal movement direction from the camera delta
        // between ticks. Used below to prefer chunks ahead of the player.
        float moveX = cameraX - prevCameraX_;
        float moveZ = cameraZ - prevCameraZ_;
        prevCameraX_ = cameraX;
        prevCameraZ_ = cameraZ;
        float moveLen = std::sqrt(moveX * moveX + moveZ * moveZ);
        if (moveLen > 0.001f) {
            float wx = moveX / moveLen;
            float wz = moveZ / moveLen;
            if (hasMoveDir_) {
                float blend = 0.4f;
                moveDirX_ = moveDirX_ * (1.0f - blend) + wx * blend;
                moveDirZ_ = moveDirZ_ * (1.0f - blend) + wz * blend;
                float ml = std::sqrt(moveDirX_ * moveDirX_ + moveDirZ_ * moveDirZ_);
                if (ml > 1e-6f) {
                    moveDirX_ /= ml;
                    moveDirZ_ /= ml;
                }
            } else {
                moveDirX_ = wx;
                moveDirZ_ = wz;
                hasMoveDir_ = true;
            }
        }
        const float dirX = moveDirX_;
        const float dirZ = moveDirZ_;

        // Horizontal camera look direction. Unlike the movement EMA this is
        // meaningful while standing still and spinning, so generation follows
        // what's actually on screen.
        float viewX = player_.getCamera().getForward().x;
        float viewZ = player_.getCamera().getForward().z;
        float viewLen = std::sqrt(viewX * viewX + viewZ * viewZ);
        if (viewLen > 1e-4f) {
            viewX /= viewLen;
            viewZ /= viewLen;
        } else {                    // pitched straight up/down: fall back to heading
            viewX = dirX;
            viewZ = dirZ;
        }

        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            for (int r = HIGH_PRIO_RADIUS + 1; r <= renderDistance; ++r) {
                auto tryQueue = [&](int gx, int gz) {
                    uint64_t key = makeChunkKey(gx, gz);
                    if (chunks_.count(key)) return;
                    if (pendingRequests_.count(key)) return;
                    if (queued >= MAX_REQUESTS_PER_FRAME) return;

                    pendingGen_.push_back({gx, gz});
                    pendingRequests_.insert(key);
                    ++queued;
                };

                // top edge: (centerZ - r)
                for (int gx = centerX - r; gx <= centerX + r; ++gx)
                    tryQueue(gx, centerZ - r);

                // bottom edge: (centerZ + r)
                for (int gx = centerX - r; gx <= centerX + r; ++gx)
                    tryQueue(gx, centerZ + r);

                // left edge: (centerX - r), skip corners
                for (int gz = centerZ - r + 1; gz <= centerZ + r - 1; ++gz)
                    tryQueue(centerX - r, gz);

                // right edge: (centerX + r), skip corners
                for (int gz = centerZ - r + 1; gz <= centerZ + r - 1; ++gz)
                    tryQueue(centerX + r, gz);

                if (queued >= MAX_REQUESTS_PER_FRAME) break;
            }

            // Re-prioritize against the CURRENT center + camera: while the
            // player moves, earlier-enqueued chunks end up behind them, so a
            // plain FIFO would drain the backlog from the back after they stop.
            // Frustum-occluded ranking: chunks actually in view are generated
            // first (so sprinting never spends cycles behind the camera), then
            // a small halo behind the player (so 180-degree turns don't show
            // holes), and only lastly the far-behind backlog. Anything not yet
            // in view is still queued, so the world fills in during idle.
            constexpr float COS_VIEW_HALF = 0.66f;   // ~48° half-angle (~46° true half-fov + margin)
            constexpr int BEHIND_HALO = 2;           // ring radius kept high-priority behind the player

            // Shared ranking: lower = generated/meshed sooner. In-view chunks
            // (nearest first, biased to view center and travel direction) beat
            // the near-behind halo, which beats the far-behind backlog.
            auto rankChunk = [centerX, centerZ, dirX, dirZ, viewX, viewZ](int px, int pz) -> float {
                int ox = px - centerX;
                int oz = pz - centerZ;
                int ring = std::max(std::abs(ox), std::abs(oz));
                float vdot = 0.0f;
                float mdot = 0.0f;
                if (ox != 0 || oz != 0) {
                    float inv = 1.0f / std::sqrt(static_cast<float>(ox * ox + oz * oz));
                    vdot = (viewX * ox + viewZ * oz) * inv;
                    mdot = (dirX * ox + dirZ * oz) * inv;
                }
                if (vdot > COS_VIEW_HALF) {
                    return static_cast<float>(ring) - vdot - 0.4f * mdot;
                }
                if (ring <= BEHIND_HALO) {
                    return 1000.0f + static_cast<float>(ring);
                }
                return 2000.0f + static_cast<float>(ring);
            };

            if (pendingGen_.size() > 1) {
                std::sort(pendingGen_.begin(), pendingGen_.end(),
                    [rankChunk](const std::pair<int, int>& a, const std::pair<int, int>& b) {
                        return rankChunk(a.first, a.second) < rankChunk(b.first, b.second);
                    });
            }

            // The mesher drains toMesh_ FIFO; keep its order view-first too so the
            // cone in front of the camera gets drawn before the backlog behind.
            if (toMesh_.size() > 1) {
                std::sort(toMesh_.begin(), toMesh_.end(),
                    [rankChunk](uint64_t a, uint64_t b) {
                        auto unpack = [](uint64_t k) {
                            return std::pair<int, int>{chunkKeyX(k), chunkKeyZ(k)};
                        };
                        auto pa = unpack(a);
                        auto pb = unpack(b);
                        return rankChunk(pa.first, pa.second) < rankChunk(pb.first, pb.second);
                    });
            }

            // Phase 3: warm the ring just outside render distance. These grids
            // are loaded (disk first, seed second) and parked, never meshed; a
            // later real request claims them via takePrefetched(). Skipped when
            // the chunk is already loaded, already queued for real, or already
            // in the prefetch ring. Scanned every tick, so the per-frame budget
            // only bounds a burst.
            {
                std::lock_guard<std::mutex> plock(prefetchMutex_);
                const int pr = renderDistance + 1;
                int pbudget = MAX_PREFETCH_PER_FRAME;
                bool added = false;
                auto tryPrefetch = [&](int px, int pz) {
                    if (pbudget <= 0) return;
                    uint64_t pkey = makeChunkKey(px, pz);
                    if (chunks_.count(pkey)) return;
                    if (pendingRequests_.count(pkey)) return;
                    if (prefetchKeys_.count(pkey)) return;
                    prefetchQueue_.push_back({px, pz});
                    prefetchKeys_.insert(pkey);
                    --pbudget;
                    added = true;
                };
                for (int px = centerX - pr; px <= centerX + pr; ++px) {
                    tryPrefetch(px, centerZ - pr);
                    tryPrefetch(px, centerZ + pr);
                }
                for (int pz = centerZ - pr + 1; pz <= centerZ + pr - 1; ++pz) {
                    tryPrefetch(centerX - pr, pz);
                    tryPrefetch(centerX + pr, pz);
                }
                if (added) prefetchCV_.notify_one();
            }
        }
        // Wake every generator, not just one. With a single generator
        // notify_one() was equivalent; with several it would hand a fresh batch
        // to one thread and leave the rest asleep, which is the same as not
        // having added them.
        if (queued > 0) noiseCV_.notify_all();

        flushPendingCleanup();
        processCompletedChunks();
        processGateRemeshResults();
        processEditResults();

        if (player_.isCursorCaptured()) {
            // Flying suppresses gravity: Player pilots the vertical velocity.
            if (!player_.isFlying()) {
                player_.setVelocityY(Gravity::apply(player_.getVelocityY(), static_cast<float>(dt)));
            }
            player_.tick(dt);
        }
    }

    std::vector<Chunk*> World::getLoadedChunks() const {
        if (chunkCacheDirty_) {
            chunkCache_.clear();
            chunkCache_.reserve(chunks_.size());
            for (auto& [key, chunk] : chunks_) {
                chunkCache_.push_back(chunk.get());
            }
            chunkCacheDirty_ = false;
        }
        return chunkCache_;
    }

} // namespace kc::engine
