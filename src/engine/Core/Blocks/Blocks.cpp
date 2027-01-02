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

        registry.add(AIR, MakePtr<AirBlock>(AIR.getIdentifier()));

        registry.add(GRASS_BLOCK, MakePtr<GrassBlock>(GRASS_BLOCK.getIdentifier(), "grass_block"));
        registry.add(FOREST_GRASS, MakePtr<GrassBlock>(FOREST_GRASS.getIdentifier(), "forest_grass_block"));
        registry.add(STONE, MakePtr<StoneBlock>(STONE.getIdentifier(), "stone_block"));
        registry.add(DIRT, MakePtr<DirtBlock>(DIRT.getIdentifier(), "dirt_block"));
        registry.add(SAND, MakePtr<SandBlock>(SAND.getIdentifier(), "sand_block"));
        registry.add(SANDSTONE, MakePtr<SandstoneBlock>(SANDSTONE.getIdentifier(), "sandstone_block"));
        registry.add(GRAVEL, MakePtr<GravelBlock>(GRAVEL.getIdentifier(), "gravel_block"));
        registry.add(WATER, MakePtr<WaterBlock>(WATER.getIdentifier(), "water_block"));
    }

} // namespace kc::engine
