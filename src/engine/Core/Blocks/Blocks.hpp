#pragma once

#include "engine/Core/Registry.hpp"
#include "engine/Core/RegistryKey.hpp"
#include "engine/Core/ResourceLocation.hpp"
#include "engine/Core/Resources/BlockModel.hpp"
#include "engine/Core/Blocks/Block.hpp"
#include "engine/Bus/MessageBus.hpp"
#include "engine/Threads/IO.hpp"

namespace kc::engine {

class Blocks {
public:
    inline static const RegistryKey<Block> AIR = Registry<Block>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("air"));
    inline static const RegistryKey<Block> GRASS_BLOCK = Registry<Block>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("grass_block"));
    inline static const RegistryKey<Block> FOREST_GRASS = Registry<Block>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("forest_grass"));
    inline static const RegistryKey<Block> STONE = Registry<Block>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("stone"));
    inline static const RegistryKey<Block> DIRT = Registry<Block>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("dirt"));
    inline static const RegistryKey<Block> SAND = Registry<Block>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("sand"));
    inline static const RegistryKey<Block> SANDSTONE = Registry<Block>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("sandstone"));
    inline static const RegistryKey<Block> GRAVEL = Registry<Block>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("gravel"));
    inline static const RegistryKey<Block> WATER = Registry<Block>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("water"));

    static void registerBlocks(int& pending);

private:

    template<typename T>
    static void loadBlock(
        const RegistryKey<Block>& key,
        std::string_view path,
        int& pending,
        Registry<Block>& registry) {
        pending++;

        MessageBus::Get().request<BlockModel>(ThreadName::Engine, [path = std::string(path)]() {
            return IO::Get().getBuiltinTemplates().getModelTemplate().load(path);
        }, ThreadName::Registry, [&key, &pending, &registry](BlockModel model) {
            registry.add(key, std::make_unique<T>(std::move(model)));
            pending--;
        });
    }
};

} // namespace kc::engine