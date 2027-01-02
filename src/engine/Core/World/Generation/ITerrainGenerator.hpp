#pragma once

#include "engine/Core/World/WorldMetadata.hpp"
#include "engine/Core/Config/TerrainGenSettings.hpp"
#include "engine/Core/World/Chunk/BlockGrid.hpp"
#include <cstdint>
#include <vector>
#include <memory>

#include "engine/Util/SharedPtr.hpp"

namespace kc::engine {

class Biome;

class ITerrainGenerator {
public:
    virtual ~ITerrainGenerator() = default;

    // Starts/bakes the generator from world metadata. Called once by World,
    // after construction and before any chunk generation is queued.
    virtual void initialize(const WorldMetadata& metadata) = 0;

    virtual std::vector<const Block*> generateBlocks(
        int gridX, int gridZ, int chunkSize, int height) = 0;
    // A materialized grid must carry the biome identifier selected for every
    // X/Z column in the same generation pass as its terrain.
    virtual SharedPtr<BlockGrid> generateBlocksGrid(
        int gridX, int gridZ, int chunkSize, int height) { return nullptr; }

    // Spawn-scan queries. SpawnFinder owns the search policy; these just expose
    // the terrain answer at a column without leaking the noise graph.
    virtual int spawnSurfaceY(int worldX, int worldZ) const = 0;
    virtual int spawnSeaLevel() const = 0;
    virtual const Biome* getBiomeAt(int worldX, int worldZ) const {
        (void)worldX;
        (void)worldZ;
        return nullptr;
    }

    // Re-seed/re-tune from an updated settings struct. Default no-op for
    // generators that read settings once.
    virtual void applySettings(const TerrainGenSettings&) {}
};

} // namespace kc::engine
