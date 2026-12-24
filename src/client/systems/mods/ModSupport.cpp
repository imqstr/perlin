#include "client/systems/mods/ModSupport.hpp"
#include "util/FileIo.hpp"

#include <chrono>
#include <cstring>
#include <fstream>

namespace perlin::mods::support {
    namespace fs = std::filesystem;

    namespace {
        constexpr int kCustomSectionId = 0;
        constexpr int kMaxSectionsToScan = 256;
        constexpr uint64_t kMaxSectionNameBytes = 64;
        constexpr uint64_t kMaxManifestBytes = 64u << 10;
        constexpr size_t kWasmHeaderBytes = 8;

        bool ReadUnsignedLeb128(std::ifstream& input, uint64_t& value) {
            value = 0;
            for (int shift = 0; shift <= 63; shift += 7) {
                const int byte = input.get();
                if (byte == EOF)
                    return false;
                value |= static_cast<uint64_t>(byte & 0x7F) << shift;
                if (!(byte & 0x80))
                    return true;
            }
            return false;
        }
    }

    int64_t UnixMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
    }

    bool ReadFile(const std::string& path, std::vector<uint8_t>& out) {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return false;
        file::ReadRest(in, out);
        return !out.empty();
    }

    std::string EmbeddedManifest(const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return {};
        char header[kWasmHeaderBytes];
        if (!in.read(header, sizeof(header)) || std::memcmp(header, "\0asm", 4) != 0)
            return {};
        for (int section = 0; section < kMaxSectionsToScan; ++section) {
            const int sectionId = in.get();
            if (sectionId == EOF)
                break;
            uint64_t sectionBytes = 0;
            if (!ReadUnsignedLeb128(in, sectionBytes))
                break;
            const std::streamoff sectionStart = in.tellg();
            if (sectionId == kCustomSectionId) {
                uint64_t nameBytes = 0;
                if (!ReadUnsignedLeb128(in, nameBytes) || nameBytes > sectionBytes ||
                    nameBytes > kMaxSectionNameBytes)
                    break;
                std::string name(static_cast<size_t>(nameBytes), '\0');
                if (nameBytes && !in.read(name.data(), static_cast<std::streamsize>(nameBytes)))
                    break;
                if (name == "perlin_manifest") {
                    const uint64_t manifestBytes =
                        sectionBytes - (static_cast<uint64_t>(in.tellg() - sectionStart));
                    if (manifestBytes == 0 || manifestBytes > kMaxManifestBytes)
                        return {};
                    std::string text(static_cast<size_t>(manifestBytes), '\0');
                    if (!in.read(text.data(), static_cast<std::streamsize>(manifestBytes)))
                        return {};
                    return text;
                }
            }
            in.clear();
            in.seekg(sectionStart + static_cast<std::streamoff>(sectionBytes));
            if (!in)
                break;
        }
        return {};
    }

    bool SafeRelative(const std::string& rel, fs::path& out) {
        if (rel.empty() || rel.size() > 240 || rel.contains('\\') || rel.contains('\0'))
            return false;
        const fs::path path = fs::path(rel).lexically_normal();
        if (path.is_absolute() || path.has_root_name() || path.has_root_directory())
            return false;
        for (const auto& part : path) {
            const std::string s = part.string();
            if (s == ".." || s.empty())
                return false;
        }
        out = path;
        return true;
    }
}
