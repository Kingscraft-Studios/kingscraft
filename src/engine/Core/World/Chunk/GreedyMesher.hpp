#pragma once

#include "engine/Core/World/Chunk/ChunkMeshContext.hpp"

namespace kc::engine {

    class GreedyMesher {
    public:
        static void meshFullCubes(const MeshContext& ctx, SubChunk& subChunk, int dirFilter = -1);
        static void meshNonFullBlocks(const MeshContext& ctx, SubChunk& subChunk, int dirFilter = -1);
        static void meshFullNonFullBoundaries(const MeshContext& ctx, SubChunk& subChunk, int dirFilter = -1);
    };

} // namespace kc::engine
