#pragma once

#include "common/IO/BinaryReader.hpp"
#include "common/IO/BinaryWriter.hpp"
#include "common/Versions.hpp"
#include "engine/Core/World/Chunk/PackedPos.hpp"
#include "engine/Core/Config/RendererSettings.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace kc::engine {

    class ChunkSerializer {
    public:
        static std::string serialize(const std::vector<std::uint64_t>& data) {
            auto& s = RendererSettings::get();
            const int N = s.chunkSize;
            const int h = s.worldHeight;

            const std::size_t cells = static_cast<std::size_t>(N) * h * N;
            std::uint32_t count = 0;
            for (std::size_t i = 0; i < cells && i < data.size(); ++i) {
                if (data[i] != 0) ++count;
            }

            std::vector<char> out;
            out.reserve(4 + 2 + 4 + static_cast<std::size_t>(count) * 12);

            common::BinaryWriter w(out);
            w.magic(common::Magics::CHUNK_BINARY_MAGIC, 4);
            w.u16(common::Versions::CHUNK_BINARY_SPARSE_VERSION);
            w.u32(count);

            for (int y = 0; y < h; ++y) {
                for (int z = 0; z < N; ++z) {
                    for (int x = 0; x < N; ++x) {
                        const std::size_t idx = static_cast<std::size_t>(y) * N * N +
                                                static_cast<std::size_t>(z) * N + x;
                        const std::uint64_t id = (idx < data.size()) ? data[idx] : 0;
                        if (id == 0) continue;
                        const PackedPos p = PackedPos::pack(x, y, z);
                        w.u32(p.value);
                        w.u64(id);
                    }
                }
            }

            return std::string(out.begin(), out.end());
        }

        static std::vector<std::uint64_t> deserialize(const std::vector<char>& data) {
            if (data.empty()) return {};
            auto& s = RendererSettings::get();
            const int N = s.chunkSize;
            const int h = s.worldHeight;

            std::vector<std::uint64_t> blockData(static_cast<std::size_t>(N) * h * N, 0);

            if (data.size() < 10) return blockData;

            common::BinaryReader r(data.data(), data.size());
            char magic[4];
            std::uint16_t version = 0;
            std::uint32_t count = 0;

            if (!r.bytes(magic, 4) ||
                std::memcmp(magic, common::Magics::CHUNK_BINARY_MAGIC, 4) != 0) {
                return blockData;
            }
            if (!r.u16(version) || !r.u32(count)) return blockData;

            for (std::uint32_t i = 0; i < count && r.remaining() >= 12; ++i) {
                std::uint32_t packedVal = 0;
                std::uint64_t id = 0;
                if (!r.u32(packedVal) || !r.u64(id)) break;

                if (version == common::Versions::CHUNK_BINARY_SPARSE_VERSION) {
                    PackedPos p(packedVal);
                    int x = 0, y = 0, z = 0;
                    p.unpack(x, y, z);
                    if (x < 0 || x >= N || y < 0 || y >= h || z < 0 || z >= N) continue;
                    const std::size_t idx = static_cast<std::size_t>(y) * N * N +
                                            static_cast<std::size_t>(z) * N + x;
                    if (idx < blockData.size()) {
                        blockData[idx] = id;
                    }
                } else {
                    const std::size_t idx = packedVal;
                    if (idx < blockData.size()) {
                        blockData[idx] = id;
                    }
                }
            }
            return blockData;
        }
    };

} // namespace kc::engine
