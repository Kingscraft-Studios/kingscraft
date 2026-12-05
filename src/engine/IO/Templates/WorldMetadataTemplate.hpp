#pragma once

#include "engine/IO/Templates/IOTemplateBase.hpp"
#include "engine/Serializer/WorldMetadataSerializer.hpp"

#include <string>
#include <vector>

namespace kc::engine {

    // Disk-backed world.kcw storage. Encoding/decoding lives in
    // WorldMetadataSerializer; this template owns the path, staged writes and
    // the missing-file policy.
    class WorldMetadataTemplate final : public IOTemplateBase {
    public:
        using LoadResult = WorldMetadataSerializer::LoadResult;
        using LoadOutcome = WorldMetadataSerializer::LoadOutcome;

        explicit WorldMetadataTemplate(DiskLayer& disk) : IOTemplateBase(disk) {}

        LoadOutcome load() {
            LoadOutcome outcome;

            // A staged write is newer than the file: flush() only runs at IO
            // shutdown, so without this every pause -> re-enter would resurrect
            // the previous session's player/spawn/time (or, on a first-ever
            // world, run the new-world spawn sweep again). Same rule as
            // RegionTemplate::load().
            if (pending_) {
                outcome.metadata = metadata_;
                outcome.metadata.settings.shape.clampToValidRanges();
                outcome.result = LoadResult::Ok;
                return outcome;
            }

            // A missing world.kcw is a brand-new world, not an error — read quietly.
            auto fileData = readBytes(worldPath, MissingFile::Ignore);
            if (!fileData || fileData->empty()) return outcome;

            std::string text(fileData->begin(), fileData->end());
            return WorldMetadataSerializer::deserialize(text);
        }

        // Queue a metadata write; flush() is the only place disk is touched,
        // so repeated saves collapse to one write (same batching as regions).
        void stageSave(const WorldMetadata& metadata) {
            metadata_ = metadata;
            pending_ = true;
        }

        bool flush() {
            if (!pending_) return true;

            std::string text = WorldMetadataSerializer::serialize(metadata_);
            if (!writeBytes(worldPath, std::vector<char>(text.begin(), text.end())))
                return false;   // keep pending_ so the metadata is retried
            pending_ = false;
            return true;
        }

    private:
        static constexpr const char* worldPath = "world/world.kcw";

        WorldMetadata metadata_;
        bool pending_ = false;
    };

} // namespace kc::engine
