#include "engine/Core/Blocks/Blocks.hpp"

#include <chrono>
#include <exception>
#include <utility>

#include "engine/Core/Blocks/AirBlock.hpp"
#include "engine/Core/Blocks/GrassBlock.hpp"
#include "engine/Core/Blocks/StoneBlock.hpp"
#include "engine/Core/Blocks/DirtBlock.hpp"
#include "engine/Core/Blocks/SandBlock.hpp"
#include "engine/Core/Blocks/SandstoneBlock.hpp"
#include "engine/Core/Blocks/GravelBlock.hpp"
#include "engine/Core/Blocks/WaterBlock.hpp"
#include "engine/Core/RegistryCatalog.hpp"
#include "engine/Util/LogUtils.hpp"
#include "engine/Util/StringUtils.hpp"

namespace kc::engine {

    namespace {
        [[maybe_unused]] const RegistryCatalog::Registration<Block> kBlocksRegistration{
            "blocks", &Blocks::registerBlocks, 0};
    }

    namespace {
        // Registry internals: the key's encoded hash is the cell value. Stamp it
        // onto the block so gameplay only needs a `const Block*` to write cells.
        void addBlock(Registry<Block>& registry, const RegistryKey<Block>& key,
                      std::unique_ptr<Block> block) {
            block->setEncodedId(key.getEncoded());
            registry.add(key, std::move(block));
        }
    }

    void Blocks::registerBlocks(RegistryBuild& build) {
        auto& registry = Registry<Block>::getRegistry();

        // Identity pass: every block exists before biomes (order 1) are built,
        // so a biome can hold a Block reference at construction time.
        addBlock(registry, AIR, std::make_unique<AirBlock>());
        addBlock(registry, GRASS_BLOCK, std::make_unique<GrassBlock>());
        addBlock(registry, FOREST_GRASS, std::make_unique<GrassBlock>());
        addBlock(registry, STONE, std::make_unique<StoneBlock>());
        addBlock(registry, DIRT, std::make_unique<DirtBlock>());
        addBlock(registry, SAND, std::make_unique<SandBlock>());
        addBlock(registry, SANDSTONE, std::make_unique<SandstoneBlock>());
        addBlock(registry, GRAVEL, std::make_unique<GravelBlock>());
        addBlock(registry, WATER, std::make_unique<WaterBlock>());

        // Payload pass: request models in parallel and fill them in place only
        // after every registry's identity pass has completed.
        loadBlock<GrassBlock>(GRASS_BLOCK, "resources/models/block/grass_block.json", build);
        loadBlock<GrassBlock>(FOREST_GRASS, "resources/models/block/forest_grass_block.json", build);
        loadBlock<StoneBlock>(STONE, "resources/models/block/stone_block.json", build);
        loadBlock<DirtBlock>(DIRT, "resources/models/block/dirt_block.json", build);
        loadBlock<SandBlock>(SAND, "resources/models/block/sand_block.json", build);
        loadBlock<SandstoneBlock>(SANDSTONE, "resources/models/block/sandstone_block.json", build);
        loadBlock<GravelBlock>(GRAVEL, "resources/models/block/gravel_block.json", build);
        loadBlock<WaterBlock>(WATER, "resources/models/block/water_block.json", build);
    }

    void Blocks::applyBlockModel(const RegistryKey<Block>& key, const std::string& path,
                                 RequestHandle<BlockModel>& handle) {
        if (!handle.enqueued()) {
            LogUtils::error(ThreadName::Worker, "Blocks", StringUtils::build(
                "Model request for block '{}' could not be enqueued", key.getIdentifier()));
            return;
        }

        try {
            // Bounded so a dead/blocked target cannot hang the registry build
            // forever. The Engine mailbox normally answers in milliseconds.
            BlockModel model = handle.get_for(std::chrono::seconds(30));
            Block* block = key;
            if (block) {
                block->setModel(std::move(model));
                return;
            }

            LogUtils::error(ThreadName::Worker, "Blocks", StringUtils::build(
                "Loaded model '{}' but block '{}' is not registered", path, key.getIdentifier()));
        } catch (const std::exception& e) {
            LogUtils::error(ThreadName::Worker, "Blocks", StringUtils::build(
                "Failed to load model '{}' for block '{}': {}", path, key.getIdentifier(), e.what()));
        }
    }

} // namespace kc::engine
