#pragma once

#include "engine/Core/Items/Item.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Registry/RegistryKey.hpp"
#include "../Resources/ResourceKey.hpp"

namespace kc::engine {

    class Block;

    class Items {
    public:
        inline static const RegistryKey<Item> GRASS_BLOCK = Registry<Item>::getRegistry().createKey(ResourceKey::withDefaultNamespace("grass_block"));
        inline static const RegistryKey<Item> FOREST_GRASS = Registry<Item>::getRegistry().createKey(ResourceKey::withDefaultNamespace("forest_grass"));
        inline static const RegistryKey<Item> STONE = Registry<Item>::getRegistry().createKey(ResourceKey::withDefaultNamespace("stone"));
        inline static const RegistryKey<Item> DIRT = Registry<Item>::getRegistry().createKey(ResourceKey::withDefaultNamespace("dirt"));
        inline static const RegistryKey<Item> SAND = Registry<Item>::getRegistry().createKey(ResourceKey::withDefaultNamespace("sand"));
        inline static const RegistryKey<Item> SANDSTONE = Registry<Item>::getRegistry().createKey(ResourceKey::withDefaultNamespace("sandstone"));
        inline static const RegistryKey<Item> GRAVEL = Registry<Item>::getRegistry().createKey(ResourceKey::withDefaultNamespace("gravel"));

        static void registerItems();

        // Block-backed item for a world block, or nullptr when none is registered.
        static const Item* findFromBlock(const Block& block);
    };

} // namespace kc::engine
