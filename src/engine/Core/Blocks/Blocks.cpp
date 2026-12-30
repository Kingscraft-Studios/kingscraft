#include "engine/Core/Blocks/Blocks.hpp"

#include <memory>

#include "engine/Core/Blocks/AirBlock.hpp"
#include "engine/Core/Blocks/GrassBlock.hpp"
#include "engine/Core/Blocks/StoneBlock.hpp"
#include "engine/Core/Blocks/DirtBlock.hpp"
#include "engine/Core/Blocks/SandBlock.hpp"
#include "engine/Core/Blocks/SandstoneBlock.hpp"
#include "engine/Core/Blocks/GravelBlock.hpp"
#include "engine/Core/Blocks/WaterBlock.hpp"
#include "engine/Core/Registry/RegistryCatalog.hpp"

namespace kc::engine {

    namespace {
        [[maybe_unused]] const RegistryCatalog::Registration<Block> kBlocksRegistration{
            "blocks", &Blocks::registerBlocks, 0};
    }

    void Blocks::registerBlocks() {
        auto& registry = Registry<Block>::getRegistry();

        registry.add(AIR, std::make_unique<AirBlock>(AIR.getIdentifier()));

        registry.add(GRASS_BLOCK, std::make_unique<GrassBlock>(GRASS_BLOCK.getIdentifier(), "grass_block"));
        registry.add(FOREST_GRASS, std::make_unique<GrassBlock>(FOREST_GRASS.getIdentifier(), "forest_grass_block"));
        registry.add(STONE, std::make_unique<StoneBlock>(STONE.getIdentifier(), "stone_block"));
        registry.add(DIRT, std::make_unique<DirtBlock>(DIRT.getIdentifier(), "dirt_block"));
        registry.add(SAND, std::make_unique<SandBlock>(SAND.getIdentifier(), "sand_block"));
        registry.add(SANDSTONE, std::make_unique<SandstoneBlock>(SANDSTONE.getIdentifier(), "sandstone_block"));
        registry.add(GRAVEL, std::make_unique<GravelBlock>(GRAVEL.getIdentifier(), "gravel_block"));
        registry.add(WATER, std::make_unique<WaterBlock>(WATER.getIdentifier(), "water_block"));
    }

} // namespace kc::engine
