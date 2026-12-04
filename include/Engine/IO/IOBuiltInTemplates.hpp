#pragma once
#include "Templates/ChunkTemplate.hpp"
#include "Templates/FontTemplate.hpp"
#include "Templates/GenericCacheTemplate.hpp"
#include "Templates/ModelTemplate.hpp"
#include "Templates/ProfilerTemplate.hpp"
#include "Templates/RegionTemplate.hpp"
#include "Templates/ShaderTemplate.hpp"
#include "Templates/TextureTemplate.hpp"
#include "Templates/WorldMetadataTemplate.hpp"

namespace kc::engine {
    class DiskLayer;

    // Main Processor Which Holds all Templates
    class IOBuiltInTemplates {
    public:
        explicit IOBuiltInTemplates(DiskLayer& disk)
            : chunkTemplate(disk), regionTemplate(disk, chunkTemplate),
              worldMetadataTemplate(disk), textureTemplate(disk),
              modelTemplate(disk, textureTemplate), cacheTemplate(disk),
              shaderTemplate(disk), fontTemplate(disk), profilerTemplate(disk) {}

        ChunkTemplate& getChunkTemplate() { return chunkTemplate; }
        RegionTemplate& getRegionTemplate() { return regionTemplate; }

        WorldMetadataTemplate& getWorldMetadataTemplate() { return worldMetadataTemplate; }

        ModelTemplate& getModelTemplate() { return modelTemplate; }
        TextureTemplate& getTextureTemplate() { return textureTemplate; }

        GenericCacheTemplate& getCacheTemplate() { return cacheTemplate; }

        ShaderTemplate& getShaderTemplate() { return shaderTemplate; }
        FontTemplate& getFontTemplate() { return fontTemplate; }

        ProfilerTemplate& getProfilerTemplate() { return profilerTemplate; }

        // Persist every staged template (regions + world metadata) in one pass.
        bool flush() {
            bool ok = regionTemplate.flush();
            ok = worldMetadataTemplate.flush() && ok;
            return ok;
        }

    private:
        ChunkTemplate chunkTemplate;
        RegionTemplate regionTemplate;
        WorldMetadataTemplate worldMetadataTemplate;

        TextureTemplate textureTemplate;
        ModelTemplate modelTemplate;

        GenericCacheTemplate cacheTemplate;

        ShaderTemplate shaderTemplate;
        FontTemplate fontTemplate;

        ProfilerTemplate profilerTemplate;
    };
}
