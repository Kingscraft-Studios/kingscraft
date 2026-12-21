#pragma once

#include "common/IO/BinaryReader.hpp"
#include "common/IO/BinaryWriter.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "vulkan/vulkan_core.h"

namespace kc::engine {

    constexpr const char* PIPELINE_CACHE_FILENAME = "pipeline.cache";

    struct PipelineCacheHeader {
        // Explicit on-disk size: 5×u32 + 16-byte UUID + u64. This deliberately
        // excludes the host struct's alignment padding (sizeof is 48).
        static constexpr std::size_t kSerializedSize = 5 * 4 + VK_UUID_SIZE + 8;

        uint32_t magic = 0;
        uint32_t version = 0;

        uint32_t vendorID = 0;
        uint32_t deviceID = 0;

        uint32_t driverVersion = 0;

        std::array<uint8_t, VK_UUID_SIZE> pipelineCacheUUID{};

        uint64_t engineVersion = 0;

        void encode(common::BinaryWriter& writer) const {
            writer.u32(magic);
            writer.u32(version);
            writer.u32(vendorID);
            writer.u32(deviceID);
            writer.u32(driverVersion);
            writer.bytes(pipelineCacheUUID.data(), pipelineCacheUUID.size());
            writer.u64(engineVersion);
        }

        static bool decode(common::BinaryReader& reader, PipelineCacheHeader& header) {
            return reader.u32(header.magic) &&
                   reader.u32(header.version) &&
                   reader.u32(header.vendorID) &&
                   reader.u32(header.deviceID) &&
                   reader.u32(header.driverVersion) &&
                   reader.bytes(header.pipelineCacheUUID.data(), header.pipelineCacheUUID.size()) &&
                   reader.u64(header.engineVersion);
        }
    };
    static_assert(PipelineCacheHeader::kSerializedSize == 44,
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
