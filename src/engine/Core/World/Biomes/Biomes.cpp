#include "engine/Core/World/Biomes/Biomes.hpp"

#include "engine/Core/World/Biomes/GrasslandsBiome.hpp"
#include "engine/Core/World/Biomes/ForestBiome.hpp"
#include "engine/Core/World/Biomes/DesertBiome.hpp"
#include "engine/Core/World/Biomes/MountainsBiome.hpp"
#include "engine/Core/World/Biomes/OceanBiome.hpp"
#include "engine/Core/World/Biomes/RiverBiome.hpp"
#include "engine/Core/World/Biomes/BeachBiome.hpp"
#include "engine/Core/Registry/Registry.hpp"
#include "engine/Core/Registry/RegistryCatalog.hpp"

namespace kc::engine {
    namespace {
        [[maybe_unused]] const RegistryCatalog::Registration<Biome> kBiomesRegistration{
            "biomes", &Biomes::registerBiomes, 2};
    }

    void Biomes::registerBiomes() {
        auto& registry = Registry<Biome>::getRegistry();

        registry.add(GRASSLANDS, MakePtr<GrasslandsBiome>(GRASSLANDS.getIdentifier()));
        registry.add(FOREST, MakePtr<ForestBiome>(FOREST.getIdentifier()));
        registry.add(DESERT, MakePtr<DesertBiome>(DESERT.getIdentifier()));
        registry.add(MOUNTAINS, MakePtr<MountainsBiome>(MOUNTAINS.getIdentifier()));
        registry.add(OCEAN, MakePtr<OceanBiome>(OCEAN.getIdentifier()));
        registry.add(RIVER, MakePtr<RiverBiome>(RIVER.getIdentifier()));
        registry.add(BEACH, MakePtr<BeachBiome>(BEACH.getIdentifier()));
    }
}
