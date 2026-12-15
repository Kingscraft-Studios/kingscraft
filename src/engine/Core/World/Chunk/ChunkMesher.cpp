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
        const BlockGrid& blockGrid,
        int N, int height,
        int yBase,
        const std::vector<uint64_t>* edgePosX,
        const std::vector<uint64_t>* edgeNegX,
        const std::vector<uint64_t>* edgePosZ,
        const std::vector<uint64_t>* edgeNegZ)
    {
        clearSubChunk(subChunk);

        MeshContext ctx(blockGrid, N, height, yBase, edgePosX, edgeNegX, edgePosZ, edgeNegZ);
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
        const BlockGrid& blockGrid,
        int N, int height,
        int yBase,
        int gate,
        const std::vector<uint64_t>* edgePosX,
        const std::vector<uint64_t>* edgeNegX,
        const std::vector<uint64_t>* edgePosZ,
        const std::vector<uint64_t>* edgeNegZ)
    {
        if (gate < 2 || gate > 5) return;

        MeshContext ctx(blockGrid, N, height, yBase, edgePosX, edgeNegX, edgePosZ, edgeNegZ);
        if (!ctx.valid()) return;

        GreedyMesher::meshFullCubes(ctx, subChunk, gate);
        GreedyMesher::meshNonFullBlocks(ctx, subChunk, gate);
        GreedyMesher::meshFullNonFullBoundaries(ctx, subChunk, gate);

        finalizeSubChunk(subChunk);
    }

    void ChunkMesher::generateSubChunk(
        SubChunk& subChunk,
        const std::vector<uint64_t>& blockIds,
        int N, int height,
        int yBase,
        const std::vector<uint64_t>* edgePosX,
        const std::vector<uint64_t>* edgeNegX,
        const std::vector<uint64_t>* edgePosZ,
        const std::vector<uint64_t>* edgeNegZ)
    {
        BlockGrid tmp(N, height);
        if (!blockIds.empty()) {
            const size_t expected = static_cast<size_t>(N) * static_cast<size_t>(height) * static_cast<size_t>(N);
            tmp.getDenseData() = blockIds;
            if (tmp.getDenseData().size() > expected) tmp.getDenseData().resize(expected);
        }
        generateSubChunk(subChunk, tmp, N, height, yBase, edgePosX, edgeNegX, edgePosZ, edgeNegZ);
    }

    void ChunkMesher::emitGateFaces(
        SubChunk& subChunk,
        const std::vector<uint64_t>& blockIds,
        int N, int height,
        int yBase,
        int gate,
        const std::vector<uint64_t>* edgePosX,
        const std::vector<uint64_t>* edgeNegX,
        const std::vector<uint64_t>* edgePosZ,
        const std::vector<uint64_t>* edgeNegZ)
    {
        BlockGrid tmp(N, height);
        if (!blockIds.empty()) {
            const size_t expected = static_cast<size_t>(N) * static_cast<size_t>(height) * static_cast<size_t>(N);
            tmp.getDenseData() = blockIds;
            if (tmp.getDenseData().size() > expected) tmp.getDenseData().resize(expected);
        }
        emitGateFaces(subChunk, tmp, N, height, yBase, gate, edgePosX, edgeNegX, edgePosZ, edgeNegZ);
    }

} // namespace kc::engine
