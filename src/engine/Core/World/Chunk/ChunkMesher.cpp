#include "engine/Core/World/Chunk/ChunkMesher.hpp"

#include "engine/Core/World/Chunk/ChunkMeshContext.hpp"
#include "engine/Core/World/Chunk/GreedyMesher.hpp"

namespace kc::engine {
namespace {

    void clearSubChunk(SubChunk& subChunk) {
        subChunk.vertices.clear();
        subChunk.indices.clear();
        subChunk.transparentVertices.clear();
        subChunk.transparentIndices.clear();
        subChunk.indexCount = 0;
        subChunk.transparentIndexCount = 0;
    }

    void finalizeSubChunk(SubChunk& subChunk) {
        subChunk.indexCount = static_cast<uint32_t>(subChunk.indices.size());
        subChunk.transparentIndexCount = static_cast<uint32_t>(subChunk.transparentIndices.size());
    }

} // namespace

    void ChunkMesher::generateSubChunk(
        SubChunk& subChunk,
        const MeshChunkData& meshData,
        int yBase)
    {
        clearSubChunk(subChunk);

        MeshContext ctx(meshData, yBase);
        if (!ctx.valid()) return;

        // Phase 1: full-cube greedy meshing (full/full culling, full/non-full deferred).
        GreedyMesher::meshFullCubes(ctx, subChunk);
        // Phase 2: non-full blocks (non-full/non-full culling, full boundary deferred).
        GreedyMesher::meshNonFullBlocks(ctx, subChunk);
        // Phase 3: full <-> non-full boundaries (partial face clipping).
        GreedyMesher::meshFullNonFullBoundaries(ctx, subChunk);

        finalizeSubChunk(subChunk);
    }

    void ChunkMesher::emitGateFaces(
        SubChunk& subChunk,
        const MeshChunkData& meshData,
        int yBase,
        int gate)
    {
        if (gate < 2 || gate > 5) return;

        MeshContext ctx(meshData, yBase);
        if (!ctx.valid()) return;

        GreedyMesher::meshFullCubes(ctx, subChunk, gate);
        GreedyMesher::meshNonFullBlocks(ctx, subChunk, gate);
        GreedyMesher::meshFullNonFullBoundaries(ctx, subChunk, gate);

        finalizeSubChunk(subChunk);
    }

} // namespace kc::engine
