#pragma once

#include "common/IO/BinaryReader.hpp"
#include "common/IO/BinaryWriter.hpp"
#include "common/Versions.hpp"
#include "engine/Core/Blocks/Block.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/World/Chunk/PackedPos.hpp"
#include "engine/Core/Config/RendererSettings.hpp"
#include "engine/IO/Validators/ChunkValidator.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace kc::engine {

    struct ChunkData {
        std::vector<const Block*> blocks;
        std::vector<std::string> biomeIdentifiers;
    };

    class ChunkSerializer {
    public:
        static std::string serialize(const std::vector<const Block*>& data,
                                     const std::vector<std::string>& biomeIdentifiers) {
            auto& s = RendererSettings::get();
            const int N = s.chunkSize;
            const int h = s.worldHeight;

            struct SparseBlock {
                std::uint32_t position;
                std::uint16_t paletteIndex;
            };
            std::vector<char> blocks;
            std::vector<std::string> blockPalette;
            std::unordered_map<std::string, std::uint16_t> blockPaletteIndices;
            std::vector<SparseBlock> sparseBlocks;
            const std::size_t cells = static_cast<std::size_t>(N) * h * N;
            sparseBlocks.reserve(std::min(cells, data.size()));

            for (int y = 0; y < h; ++y) {
                for (int z = 0; z < N; ++z) {
                    for (int x = 0; x < N; ++x) {
                        const std::size_t idx = static_cast<std::size_t>(y) * N * N +
                                                static_cast<std::size_t>(z) * N + x;
                        const Block* block = (idx < data.size()) ? data[idx] : nullptr;
                        if (!block || block->isAir()) continue;
                        const std::string& identifier = block->getName();
                        if (!isValidIdentifier(identifier) ||
                            identifier.size() > std::numeric_limits<std::uint16_t>::max()) {
                            throw std::invalid_argument("Chunk payload block has an invalid resource name");
                        }
                        auto paletteIt = blockPaletteIndices.find(identifier);
                        if (paletteIt == blockPaletteIndices.end()) {
                            if (Registry<Block>::getRegistry().get(identifier) != block)
                                throw std::invalid_argument("Chunk payload block is not registered under its name");
                            if (blockPalette.size() >= std::numeric_limits<std::uint16_t>::max())
                                throw std::invalid_argument("Chunk payload block palette is too large");
                            const auto paletteIndex = static_cast<std::uint16_t>(blockPalette.size());
                            blockPalette.push_back(identifier);
                            paletteIt = blockPaletteIndices.emplace(identifier, paletteIndex).first;
                        }
                        const PackedPos p = PackedPos::pack(x, y, z);
                        sparseBlocks.push_back({p.value, paletteIt->second});
                    }
                }
            }

            common::BinaryWriter blockWriter(blocks);
            blockWriter.u16(static_cast<std::uint16_t>(blockPalette.size()));
            for (const std::string& identifier : blockPalette) {
                blockWriter.u16(static_cast<std::uint16_t>(identifier.size()));
                blockWriter.bytes(identifier.data(), identifier.size());
            }
            if (sparseBlocks.size() > std::numeric_limits<std::uint32_t>::max())
                throw std::invalid_argument("Chunk payload has too many sparse block entries");
            blockWriter.u32(static_cast<std::uint32_t>(sparseBlocks.size()));
            for (const SparseBlock& block : sparseBlocks) {
                blockWriter.u32(block.position);
                blockWriter.u16(block.paletteIndex);
            }

            std::vector<char> biomes;
            const bool hasBiomes = encodeBiomes(biomeIdentifiers, N, biomes);
            if (!hasBiomes)
                throw std::invalid_argument("Chunk payload requires one valid biome identifier per column");

            std::vector<char> out;
            out.reserve(8 + blocks.size() + biomes.size() + 10);
            common::BinaryWriter w(out);
            w.magic(common::Magics::CHUNK_BINARY_MAGIC, 4);
            w.u16(common::Versions::CHUNK_FORMAT_VERSION);
            w.u16(2);
            writeSection(w, SECTION_BLOCKS, blocks);
            writeSection(w, SECTION_BIOMES, biomes);

            return std::string(out.begin(), out.end());
        }

        static ChunkData deserialize(const std::vector<char>& data) {
            ChunkData chunkData;
            if (data.empty()) return chunkData;
            auto& s = RendererSettings::get();
            const int N = s.chunkSize;
            const int h = s.worldHeight;

            if (data.size() < 6) return chunkData;

            common::BinaryReader r(data.data(), data.size());
            char magic[4];
            std::uint16_t version = 0;

            if (!r.bytes(magic, 4) || !r.u16(version) ||
                !ChunkValidator::isPayloadHeaderValid(magic, sizeof(magic), version))
                return chunkData;

            ChunkData decoded;
            decoded.blocks.assign(static_cast<std::size_t>(N) * h * N, nullptr);
            std::uint16_t sectionCount = 0;
            if (!r.u16(sectionCount)) return chunkData;
            bool sawBlocks = false;
            bool sawBiomes = false;
            for (std::uint16_t i = 0; i < sectionCount; ++i) {
                std::uint8_t type = 0;
                std::uint32_t length = 0;
                if (!r.u8(type) || !r.u32(length) || length > r.remaining()) return chunkData;

                common::BinaryReader section(data.data() + r.position(), length);
                if (type == SECTION_BLOCKS) {
                    if (sawBlocks || !readSparseBlocks(section, decoded.blocks, N, h))
                        return chunkData;
                    sawBlocks = true;
                } else if (type == SECTION_BIOMES) {
                    if (sawBiomes || !decodeBiomes(section, N, decoded.biomeIdentifiers))
                        return chunkData;
                    sawBiomes = true;
                }
                if (!r.skip(length)) return chunkData;
            }
            if (!sawBlocks || !sawBiomes || r.remaining() != 0) return chunkData;
            return decoded;
        }

    private:
        static constexpr std::uint8_t SECTION_BLOCKS = 1;
        static constexpr std::uint8_t SECTION_BIOMES = 2;

        static void writeSection(common::BinaryWriter& writer, std::uint8_t type,
                                 const std::vector<char>& payload) {
            writer.u8(type);
            writer.u32(static_cast<std::uint32_t>(payload.size()));
            writer.bytes(payload.data(), payload.size());
        }

        static std::uint8_t bitsForPalette(std::size_t size) {
            std::uint8_t bits = 0;
            std::size_t capacity = 1;
            while (capacity < size) {
                ++bits;
                capacity <<= 1;
            }
            return bits;
        }

        static bool encodeBiomes(const std::vector<std::string>& identifiers, int chunkSize,
                                 std::vector<char>& payload) {
            if (chunkSize <= 0) return false;
            const std::size_t columns = static_cast<std::size_t>(chunkSize) * chunkSize;
            if (identifiers.size() != columns || columns > std::numeric_limits<std::uint32_t>::max())
                return false;

            std::vector<std::string> palette;
            std::unordered_map<std::string, std::uint16_t> paletteIndices;
            std::vector<std::uint16_t> indices;
            indices.reserve(columns);
            for (const std::string& identifier : identifiers) {
                if (!isValidIdentifier(identifier) || identifier.size() > std::numeric_limits<std::uint16_t>::max())
                    return false;
                auto it = paletteIndices.find(identifier);
                if (it == paletteIndices.end()) {
                    if (palette.size() >= std::numeric_limits<std::uint16_t>::max()) return false;
                    const auto paletteIndex = static_cast<std::uint16_t>(palette.size());
                    palette.push_back(identifier);
                    it = paletteIndices.emplace(identifier, paletteIndex).first;
                }
                indices.push_back(it->second);
            }

            const std::uint8_t bits = bitsForPalette(palette.size());
            const std::size_t packedSize = (columns * bits + 7) / 8;
            std::vector<char> packed(packedSize, 0);
            for (std::size_t i = 0; i < indices.size(); ++i) {
                for (std::uint8_t bit = 0; bit < bits; ++bit) {
                    if ((indices[i] & (static_cast<std::uint16_t>(1u) << bit)) == 0) continue;
                    const std::size_t bitIndex = i * bits + bit;
                    packed[bitIndex / 8] |= static_cast<char>(1u << (bitIndex % 8));
                }
            }

            common::BinaryWriter writer(payload);
            writer.u16(static_cast<std::uint16_t>(palette.size()));
            for (const std::string& identifier : palette) {
                writer.u16(static_cast<std::uint16_t>(identifier.size()));
                writer.bytes(identifier.data(), identifier.size());
            }
            writer.u32(static_cast<std::uint32_t>(columns));
            writer.u8(bits);
            writer.bytes(packed.data(), packed.size());
            return true;
        }

        static bool decodeBiomes(common::BinaryReader& reader, int chunkSize,
                                 std::vector<std::string>& identifiers) {
            if (chunkSize <= 0) return false;
            std::uint16_t paletteCount = 0;
            if (!reader.u16(paletteCount) || paletteCount == 0) return false;

            std::vector<std::string> palette;
            palette.reserve(paletteCount);
            for (std::uint16_t i = 0; i < paletteCount; ++i) {
                std::uint16_t length = 0;
                if (!reader.u16(length) || length == 0 || length > reader.remaining()) return false;
                std::string identifier(length, '\0');
                if (!reader.bytes(identifier.data(), length)) return false;
                if (!isValidIdentifier(identifier)) return false;
                palette.push_back(std::move(identifier));
            }

            const std::size_t expectedColumns = static_cast<std::size_t>(chunkSize) * chunkSize;
            std::uint32_t columnCount = 0;
            std::uint8_t bits = 0;
            if (!reader.u32(columnCount) || columnCount != expectedColumns || !reader.u8(bits)) return false;
            if (bits != bitsForPalette(paletteCount)) return false;

            const std::uint64_t bitCount = static_cast<std::uint64_t>(columnCount) * bits;
            const std::size_t packedSize = static_cast<std::size_t>((bitCount + 7) / 8);
            if (packedSize != reader.remaining()) return false;
            std::vector<char> packed(packedSize);
            if (!reader.bytes(packed.data(), packed.size())) return false;

            std::vector<std::string> decoded(columnCount);
            for (std::size_t i = 0; i < decoded.size(); ++i) {
                std::uint16_t index = 0;
                for (std::uint8_t bit = 0; bit < bits; ++bit) {
                    const std::size_t bitIndex = i * bits + bit;
                    if ((static_cast<std::uint8_t>(packed[bitIndex / 8]) &
                         (1u << (bitIndex % 8))) != 0) {
                        index |= static_cast<std::uint16_t>(1u << bit);
                    }
                }
                if (index >= palette.size()) return false;
                decoded[i] = palette[index];
            }
            identifiers = std::move(decoded);
            return true;
        }

        static bool readSparseBlocks(common::BinaryReader& reader, std::vector<const Block*>& blocks,
                                     int chunkSize, int height) {
            std::uint16_t paletteCount = 0;
            if (!reader.u16(paletteCount)) return false;

            std::vector<const Block*> palette;
            std::unordered_set<std::string> paletteNames;
            palette.reserve(paletteCount);
            for (std::uint16_t i = 0; i < paletteCount; ++i) {
                std::uint16_t length = 0;
                if (!reader.u16(length) || length == 0 || length > reader.remaining()) return false;
                std::string identifier(length, '\0');
                if (!reader.bytes(identifier.data(), length) || !isValidIdentifier(identifier) ||
                    !paletteNames.emplace(identifier).second) return false;
                const Block* block = Registry<Block>::getRegistry().get(identifier);
                if (!block || block->isAir()) return false;
                palette.push_back(block);
            }

            std::uint32_t count = 0;
            if (!reader.u32(count)) return false;
            if (count > blocks.size() || (count != 0 && palette.empty()) ||
                reader.remaining() != static_cast<std::uint64_t>(count) * 6) return false;
            std::vector<bool> seen(blocks.size(), false);
            for (std::uint32_t i = 0; i < count; ++i) {
                std::uint32_t packedVal = 0;
                std::uint16_t paletteIndex = 0;
                if (!reader.u32(packedVal) || !reader.u16(paletteIndex) || paletteIndex >= palette.size()) return false;

                PackedPos p(packedVal);
                int x = 0, y = 0, z = 0;
                p.unpack(x, y, z);
                if (x < 0 || x >= chunkSize || y < 0 || y >= height || z < 0 || z >= chunkSize)
                    return false;
                const std::size_t idx = static_cast<std::size_t>(y) * chunkSize * chunkSize +
                                        static_cast<std::size_t>(z) * chunkSize + x;
                if (idx >= blocks.size() || seen[idx]) return false;
                blocks[idx] = palette[paletteIndex];
                seen[idx] = true;
            }
            return reader.remaining() == 0;
        }

        static bool isValidIdentifier(const std::string& identifier) {
            const std::size_t separator = identifier.find(':');
            return separator != std::string::npos && separator > 0 && separator + 1 < identifier.size() &&
                   identifier.find(':', separator + 1) == std::string::npos;
        }
    };

} // namespace kc::engine
