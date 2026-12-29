#pragma once
#include "engine/Core/World/Biomes/Biome.hpp"
#include "engine/Core/Registry/RegistryKey.hpp"
#include "engine/Core/Registry/Registry.hpp"

namespace kc::engine {

    class Biomes {
    public:
        inline static const RegistryKey<Biome> GRASSLANDS = Registry<Biome>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("grasslands"));
        inline static const RegistryKey<Biome> FOREST = Registry<Biome>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("forest"));
        inline static const RegistryKey<Biome> DESERT = Registry<Biome>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("desert"));
        inline static const RegistryKey<Biome> MOUNTAINS = Registry<Biome>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("mountains"));
        inline static const RegistryKey<Biome> OCEAN = Registry<Biome>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("ocean"));
        inline static const RegistryKey<Biome> RIVER = Registry<Biome>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("river"));
        inline static const RegistryKey<Biome> BEACH = Registry<Biome>::getRegistry().createKey(ResourceLocation::withDefaultNamespace("beach"));

        static void registerBiomes();
    };
}
