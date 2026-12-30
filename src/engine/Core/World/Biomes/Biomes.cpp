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

        registry.add(GRASSLANDS, std::make_unique<GrasslandsBiome>(GRASSLANDS.getIdentifier()));
        registry.add(FOREST, std::make_unique<ForestBiome>(FOREST.getIdentifier()));
        registry.add(DESERT, std::make_unique<DesertBiome>(DESERT.getIdentifier()));
        registry.add(MOUNTAINS, std::make_unique<MountainsBiome>(MOUNTAINS.getIdentifier()));
        registry.add(OCEAN, std::make_unique<OceanBiome>(OCEAN.getIdentifier()));
        registry.add(RIVER, std::make_unique<RiverBiome>(RIVER.getIdentifier()));
        registry.add(BEACH, std::make_unique<BeachBiome>(BEACH.getIdentifier()));
    }
}
