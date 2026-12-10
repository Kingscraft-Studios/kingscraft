#include "engine/Core/World/Biomes/Biomes.hpp"

#include "engine/Core/World/Biomes/GrasslandsBiome.hpp"
#include "engine/Core/World/Biomes/ForestBiome.hpp"
#include "engine/Core/World/Biomes/DesertBiome.hpp"
#include "engine/Core/World/Biomes/MountainsBiome.hpp"
#include "engine/Core/World/Biomes/OceanBiome.hpp"
#include "engine/Core/World/Biomes/RiverBiome.hpp"
#include "engine/Core/RegistryCatalog.hpp"

namespace kc::engine {
    namespace {
        [[maybe_unused]] const RegistryCatalog::Registration<Biome> kBiomesRegistration{
            "biomes", &Biomes::registerBiomes, 1};
    }

    void Biomes::registerBiomes(RegistryBuild& build) {
        auto& registry = Registry<Biome>::getRegistry();

        registry.add(GRASSLANDS, std::make_unique<GrasslandsBiome>());
        registry.add(FOREST, std::make_unique<ForestBiome>());
        registry.add(DESERT, std::make_unique<DesertBiome>());
        registry.add(MOUNTAINS, std::make_unique<MountainsBiome>());
        registry.add(OCEAN, std::make_unique<OceanBiome>());
        registry.add(RIVER, std::make_unique<RiverBiome>());
    }
}
