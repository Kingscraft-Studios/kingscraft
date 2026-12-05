#pragma once

#include <cstdint>

namespace kc::common {

    class Versions {
    public:
        // Engine identity
        static constexpr const char* ENGINE_VERSION = "1.0.0-PreAlpha";

        // World metadata file (world.kcw)
        static constexpr std::uint32_t WORLD_FORMAT_VERSION = 2;
        static constexpr std::uint32_t GENERATOR_ID = 1;
        static constexpr std::uint32_t GENERATOR_VERSION = 4;
        static constexpr std::uint32_t BLOCK_REGISTRY_VERSION = 1;

        // Region/chunk container (KCR/KCH)
        static constexpr std::uint16_t REGION_FORMAT_VERSION = 1;
        static constexpr std::uint16_t CHUNK_FORMAT_VERSION = 1;

        // Chunk sparse payload (KCSB)
        static constexpr std::uint16_t CHUNK_BINARY_SPARSE_VERSION = 2;

        // Caches
        static constexpr std::uint32_t SHADER_CACHE_VERSION = 1;
        static constexpr std::uint32_t PIPELINE_CACHE_VERSION = 1;
        static constexpr std::uint64_t ENGINE_CACHE_VERSION = 1;
    };

    class Magics {
    public:
        // World metadata text header (world.kcw).
        static constexpr const char* WORLD_METADATA_MAGIC = "#K";

        // Binary region container (.kcr): "KCR" plus one format byte.
        static constexpr char REGION_MAGIC[4] = {'K', 'C', 'R', 0x01};

        // Chunk record inside a region container: "KCH" plus one format byte.
        static constexpr char CHUNK_MAGIC[4] = {'K', 'C', 'H', 0x01};

        // Serialized chunk payload on disk ("KCSB").
        static constexpr char CHUNK_BINARY_MAGIC[4] = {'K', 'C', 'S', 'B'};

        // Compiled shader cache entry ("KSCH").
        static constexpr std::uint32_t SHADER_CACHE_MAGIC = 0x4B534348;

        // Vulkan pipeline cache header ("KPCH").
        static constexpr std::uint32_t PIPELINE_CACHE_MAGIC = 0x4B504348;
    };

} // namespace kc::common
