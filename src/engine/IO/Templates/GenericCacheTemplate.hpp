#pragma once
#include "common/IO/BinaryReader.hpp"
#include "engine/Util/StringUtils.hpp"
#include "common/IO/BinaryWriter.hpp"
#include "engine/IO/Templates/IOTemplateBase.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kc::engine {

    class GenericCacheTemplate final : public IOTemplateBase {
    public:
        explicit GenericCacheTemplate(DiskLayer& disk) : IOTemplateBase(disk) {}

        // Typed header read against the cache directory. Header must expose
        // kSerializedSize and a static decode(BinaryReader&, Header&), so the
        // on-disk bytes are never a raw struct dump.
        template <typename Header>
        bool readHeader(const std::string& filename, Header& header, MissingFile missing = MissingFile::Warn) {
            std::array<char, Header::kSerializedSize> raw{};
            if (!IOTemplateBase::readHeader(path(filename), raw.data(), raw.size(), missing))
                return false;

            common::BinaryReader reader(raw.data(), raw.size());
            return Header::decode(reader, header);
        }

        // Payload that follows a headerSize-byte header. Missing/short -> nullopt.
        std::optional<std::vector<char>> readPayload(const std::string& filename, std::size_t headerSize, MissingFile missing = MissingFile::Warn) {
            auto bytes = readBytes(path(filename), missing);
            if (!bytes || bytes->size() < headerSize) return std::nullopt;
            return std::vector(bytes->begin() + headerSize, bytes->end());
        }

        // Replace the whole cache file: encoded header immediately followed by
        // payload.
        template <typename Header>
        void write(const std::string& filename, const Header& header, const std::vector<char>& payload) {
            std::vector<char> out;
            out.reserve(Header::kSerializedSize + payload.size());

            common::BinaryWriter writer(out);
            header.encode(writer);
            out.insert(out.end(), payload.begin(), payload.end());

            writeBytes(path(filename), out);
        }

    private:
        static std::string path(const std::string& filename) {
            return StringUtils::build("{}/{}", DIRECTORY, filename);
        }

        static constexpr std::string_view DIRECTORY = "cache";
    };
}
