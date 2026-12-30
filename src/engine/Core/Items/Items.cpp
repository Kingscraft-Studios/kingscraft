#include "engine/Core/Items/Items.hpp"

#include "engine/Core/Blocks/Blocks.hpp"
#include "engine/Core/Items/BlockItem.hpp"
#include "engine/Core/Registry/RegistryCatalog.hpp"
#include <memory>

namespace kc::engine {

    namespace {
        // Items depend on blocks being registered first, so build after Blocks
        // (order 0).
        [[maybe_unused]] const RegistryCatalog::Registration<Item> kItemsRegistration{
            "items", &Items::registerItems, 1};
    }

    void Items::registerItems() {
        auto& registry = Registry<Item>::getRegistry();

        registry.add(GRASS_BLOCK, std::make_unique<BlockItem>(GRASS_BLOCK.getIdentifier(), Blocks::GRASS_BLOCK));
        registry.add(FOREST_GRASS, std::make_unique<BlockItem>(FOREST_GRASS.getIdentifier(), Blocks::FOREST_GRASS));
        registry.add(STONE, std::make_unique<BlockItem>(STONE.getIdentifier(), Blocks::STONE));
        registry.add(DIRT, std::make_unique<BlockItem>(DIRT.getIdentifier(), Blocks::DIRT));
        registry.add(SAND, std::make_unique<BlockItem>(SAND.getIdentifier(), Blocks::SAND));
        registry.add(SANDSTONE, std::make_unique<BlockItem>(SANDSTONE.getIdentifier(), Blocks::SANDSTONE));
        registry.add(GRAVEL, std::make_unique<BlockItem>(GRAVEL.getIdentifier(), Blocks::GRAVEL));
    }

    const Item* Items::findFromBlock(const Block& block) {
        const Item* found = nullptr;
        Registry<Item>::getRegistry().forEach([&](const std::string&, const Item& item) {
            if (const auto* blockItem = dynamic_cast<const BlockItem*>(&item)) {
                if (&blockItem->getBlock() == &block) found = &item;
            }
        });
        return found;
    }

} // namespace kc::engine
