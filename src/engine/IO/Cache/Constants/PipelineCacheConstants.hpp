#pragma once

#include "common/IO/BinaryReader.hpp"
#include "common/IO/BinaryWriter.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "vulkan/vulkan_core.h"

namespace kc::engine {

    constexpr const char* PIPELINE_CACHE_FILENAME = "pipeline.cache";

    struct PipelineCacheHeader {
        static constexpr std::size_t ENGINE_VERSION_SIZE = 64;
        static constexpr std::size_t kSerializedSize = 5 * 4 + VK_UUID_SIZE + ENGINE_VERSION_SIZE;

        uint32_t magic = 0;
        uint32_t version = 0;

        uint32_t vendorID = 0;
        uint32_t deviceID = 0;

        uint32_t driverVersion = 0;

        std::array<uint8_t, VK_UUID_SIZE> pipelineCacheUUID{};

        std::array<char, ENGINE_VERSION_SIZE> engineVersion{};

        bool setEngineVersion(std::string_view value) {
            if (value.empty() || value.size() >= engineVersion.size()) return false;
            engineVersion.fill('\0');
            std::copy(value.begin(), value.end(), engineVersion.begin());
            return true;
        }

        void encode(common::BinaryWriter& writer) const {
            writer.u32(magic);
            writer.u32(version);
            writer.u32(vendorID);
            writer.u32(deviceID);
            writer.u32(driverVersion);
            writer.bytes(pipelineCacheUUID.data(), pipelineCacheUUID.size());
            writer.bytes(engineVersion.data(), engineVersion.size());
        }

        static bool decode(common::BinaryReader& reader, PipelineCacheHeader& header) {
            return reader.u32(header.magic) &&
                   reader.u32(header.version) &&
                   reader.u32(header.vendorID) &&
                   reader.u32(header.deviceID) &&
                   reader.u32(header.driverVersion) &&
                   reader.bytes(header.pipelineCacheUUID.data(), header.pipelineCacheUUID.size()) &&
                   reader.bytes(header.engineVersion.data(), header.engineVersion.size()) &&
                   std::find(header.engineVersion.begin(), header.engineVersion.end(), '\0') !=
                       header.engineVersion.end();
        }
    };
    static_assert(PipelineCacheHeader::kSerializedSize == 100,
                  "PipelineCacheHeader serialized layout must be stable");

    struct PipelineCacheValidationInfo {
        uint32_t vendorID = 0;
        uint32_t deviceID = 0;
        uint32_t driverVersion = 0;

        std::array<uint8_t, VK_UUID_SIZE> pipelineCacheUUID{};

        std::string deviceName;
        std::string driverName;
    };

} // namespace kc::engine
