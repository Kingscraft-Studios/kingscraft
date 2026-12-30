#pragma once

#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Registry/RegistryKey.hpp"
#include "engine/Core/Resources/ResourceKey.hpp"
#include "engine/Core/World/Biomes/Biome.hpp"

namespace kc::engine {

    class Biomes {
    public:
        inline static const RegistryKey<Biome> GRASSLANDS = Registry<Biome>::getRegistry().createKey(ResourceKey::withDefaultNamespace("grasslands"));
        inline static const RegistryKey<Biome> FOREST = Registry<Biome>::getRegistry().createKey(ResourceKey::withDefaultNamespace("forest"));
        inline static const RegistryKey<Biome> DESERT = Registry<Biome>::getRegistry().createKey(ResourceKey::withDefaultNamespace("desert"));
        inline static const RegistryKey<Biome> MOUNTAINS = Registry<Biome>::getRegistry().createKey(ResourceKey::withDefaultNamespace("mountains"));
        inline static const RegistryKey<Biome> OCEAN = Registry<Biome>::getRegistry().createKey(ResourceKey::withDefaultNamespace("ocean"));
        inline static const RegistryKey<Biome> RIVER = Registry<Biome>::getRegistry().createKey(ResourceKey::withDefaultNamespace("river"));
        inline static const RegistryKey<Biome> BEACH = Registry<Biome>::getRegistry().createKey(ResourceKey::withDefaultNamespace("beach"));

        static void registerBiomes();
    };
}
