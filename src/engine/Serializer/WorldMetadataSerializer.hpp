#pragma once

#include "common/Versions.hpp"
#include "engine/Core/World/WorldMetadata.hpp"
#include "engine/Util/StringUtils.hpp"

#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace kc::engine {

    class WorldMetadataSerializer {
    public:
        enum class LoadResult { Ok, NotFound, Invalid };

        struct LoadOutcome {
            LoadResult result = LoadResult::NotFound;
            WorldMetadata metadata;
        };

        static std::string serialize(const WorldMetadata& metadata) {
            // Write back the values actually in use, so a hand-edited dial that
            // had to be clamped (see clampToValidRanges) reads back correctly.
            TerrainShape shape = metadata.settings.shape;
            shape.clampToValidRanges();

            std::ostringstream out;
            out << common::Magics::WORLD_METADATA_MAGIC << ' ' << common::Versions::WORLD_FORMAT_VERSION << '\n';
            out << "#S " << metadata.settings.seed << '\n';
            out << "#SL " << metadata.settings.seaLevel << '\n';
            out << "#RB " << writeFloat(shape.reliefBlocks) << '\n';
            out << "#LP " << writeFloat(shape.lowlandPlain) << '\n';
            out << "#LH " << writeFloat(shape.lowlandHill) << '\n';
            out << "#LT " << writeFloat(shape.lowlandTall) << '\n';
            out << "#RV " << (shape.riversEnabled ? 1 : 0) << '\n';
            out << "#RW " << writeFloat(shape.riverWavelengthBlocks) << '\n';
            out << "#RC " << writeFloat(shape.riverChannelHalfWidth) << '\n';
            out << "#RK " << writeFloat(shape.riverBankWidth) << '\n';
            out << "#RD " << writeFloat(shape.riverDepthBlocks) << '\n';
            out << "#G " << metadata.generatorId << ' ' << metadata.generatorVersion << '\n';
            out << "#B " << metadata.blockRegistryVersion << '\n';
            out << "#W " << metadata.worldTime << '\n';
            out << "#SP " << writeFloat(metadata.spawnPos.x) << ' ' << writeFloat(metadata.spawnPos.y) << ' ' << writeFloat(metadata.spawnPos.z) << '\n';
            out << "#PL " << writeFloat(metadata.playerPos.x) << ' ' << writeFloat(metadata.playerPos.y) << ' ' << writeFloat(metadata.playerPos.z) << '\n';
            out << "#PY " << writeFloat(metadata.yaw) << ' ' << writeFloat(metadata.pitch) << '\n';
            return out.str();
        }

        static LoadOutcome deserialize(std::string_view text) {
            LoadOutcome outcome;
            if (text.find_first_not_of(" \t\r\n") == std::string_view::npos) return outcome;

            auto fail = [&outcome]() -> LoadOutcome {
                outcome.result = LoadResult::Invalid;
                return outcome;
            };

            bool versionOk = false;
            for (const auto& line : StringUtils::splitLines(std::string(text))) {
                std::istringstream iss(line);
                std::string tag;
                if (!(iss >> tag)) continue;

                if (tag == common::Magics::WORLD_METADATA_MAGIC) {
                    uint32_t v = 0;
                    if (!(iss >> v) || v != common::Versions::WORLD_FORMAT_VERSION) return fail();
                    versionOk = true;
                } else if (tag == "#S") {
                    if (!(iss >> outcome.metadata.settings.seed)) return fail();
                } else if (tag == "#SL") {
                    // Optional: worlds written before the vanilla pipeline have no
                    // #SL line, and keeping the default is the right reading for
                    // them (the old generator hardcoded its own water level).
                    if (!(iss >> outcome.metadata.settings.seaLevel)) return fail();
                } else if (tag == "#RB") {
                    // Terrain dials are optional for the same reason #SL is: a
                    // world saved before the dials existed keeps vanilla terrain.
                    if (!(iss >> outcome.metadata.settings.shape.reliefBlocks)) return fail();
                } else if (tag == "#LP") {
                    if (!(iss >> outcome.metadata.settings.shape.lowlandPlain)) return fail();
                } else if (tag == "#LH") {
                    if (!(iss >> outcome.metadata.settings.shape.lowlandHill)) return fail();
                } else if (tag == "#LT") {
                    if (!(iss >> outcome.metadata.settings.shape.lowlandTall)) return fail();
                } else if (tag == "#RV") {
                    // River dials are optional for the same reason #SL is: a
                    // world saved before rivers existed keeps the defaults, and
                    // each dial has its own tag so one of them can be added
                    // later without the others having to be present.
                    int riversOn = 1;
                    if (!(iss >> riversOn)) return fail();
                    outcome.metadata.settings.shape.riversEnabled = riversOn != 0;
                } else if (tag == "#RW") {
                    if (!(iss >> outcome.metadata.settings.shape.riverWavelengthBlocks)) return fail();
                } else if (tag == "#RC") {
                    if (!(iss >> outcome.metadata.settings.shape.riverChannelHalfWidth)) return fail();
                } else if (tag == "#RK") {
                    if (!(iss >> outcome.metadata.settings.shape.riverBankWidth)) return fail();
                } else if (tag == "#RD") {
                    if (!(iss >> outcome.metadata.settings.shape.riverDepthBlocks)) return fail();
                } else if (tag == "#G") {
                    if (!(iss >> outcome.metadata.generatorId >> outcome.metadata.generatorVersion)) return fail();
                } else if (tag == "#B") {
                    if (!(iss >> outcome.metadata.blockRegistryVersion)) return fail();
                } else if (tag == "#W") {
                    if (!(iss >> outcome.metadata.worldTime)) return fail();
                } else if (tag == "#SP") {
                    if (!(iss >> outcome.metadata.spawnPos.x >> outcome.metadata.spawnPos.y >> outcome.metadata.spawnPos.z)) return fail();
                } else if (tag == "#PL") {
                    if (!(iss >> outcome.metadata.playerPos.x >> outcome.metadata.playerPos.y >> outcome.metadata.playerPos.z)) return fail();
                } else if (tag == "#PY") {
                    if (!(iss >> outcome.metadata.yaw >> outcome.metadata.pitch)) return fail();
                }
            }

            if (!versionOk) return fail();
            // A hand-edited dial must not be able to invert the spline knots.
            outcome.metadata.settings.shape.clampToValidRanges();
            outcome.result = LoadResult::Ok;
            return outcome;
        }

    private:
        static std::string writeFloat(float v) {
            std::ostringstream ss;
            ss << std::setprecision(9) << v;
            return ss.str();
        }
    };

} // namespace kc::engine
