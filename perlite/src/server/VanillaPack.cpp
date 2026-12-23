#include "server/VanillaPack.hpp"

#include "util/FileIo.hpp"
#include "common/Json.hpp"
#include "common/Log.hpp"

#include <miniz.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <vector>

namespace perlin::server::vanillapack {
    namespace fs = std::filesystem;

    namespace {
        bool Complete(const fs::path& dir) {
            std::error_code ec;
            return fs::is_directory(fs::path(dir) / "entities", ec) ||
                   fs::is_directory(fs::path(dir) / "block_shapes", ec) ||
                   fs::is_directory(fs::path(dir) / "blocks", ec) ||
                   fs::is_directory(fs::path(dir) / "loot_tables", ec);
        }
        // "behavior_packs/vanilla_1.21.30/" -> {1, 21, 30}; the base pack sorts first.
        std::vector<int> PackVersion(const std::string& pack) {
            std::vector<int> v;
            if (pack == "vanilla")
                return v;
            size_t at = std::strlen("vanilla_");
            while (at < pack.size()) {
                v.push_back(std::atoi(pack.c_str() + at));
                const size_t dot = pack.find('.', at);
                if (dot == std::string::npos)
                    break;
                at = dot + 1;
            }
            return v;
        }

        bool IsVanillaPack(const std::string& pack) {
            if (pack == "vanilla")
                return true;
            if (!pack.starts_with("vanilla_") || pack.size() <= 8)
                return false;
            for (size_t i = 8; i < pack.size(); i++)
                if (!std::isdigit(static_cast<unsigned char>(pack[i])) && pack[i] != '.')
                    return false;
            return true;
        }

        bool Safe(const std::string& rel) {
            return !rel.empty() && !rel.contains("..") && rel.front() != '/' && !rel.contains(':') &&
                   !rel.contains('\\');
        }

    }

    bool ReadArchive(const std::string& bytes,
                     const std::function<void(const std::string&, std::string_view)>& each) {
        // The game's packed folder: an 8-byte magic, the entry count and a version, then 256-byte
        // entries (name length, name, offset and size of the contents), then the contents.
        constexpr uint64_t kMagic = 0x267052A0B125277DULL;
        if (bytes.size() < 16)
            return false;
        uint64_t magic = 0;
        std::memcpy(&magic, bytes.data(), 8);
        if (magic != kMagic)
            return false;
        uint32_t count = 0;
        std::memcpy(&count, bytes.data() + 8, 4);
        const size_t base = 16 + static_cast<size_t>(count) * 256;
        if (base > bytes.size())
            return false;
        for (uint32_t i = 0; i < count; i++) {
            const char* e = bytes.data() + 16 + static_cast<size_t>(i) * 256;
            const size_t len = std::min<size_t>(static_cast<unsigned char>(e[0]), 247);
            const std::string name(e + 1, len);
            uint32_t offset = 0, size = 0;
            std::memcpy(&offset, e + 248, 4);
            std::memcpy(&size, e + 252, 4);
            if (base + static_cast<size_t>(offset) + size > bytes.size())
                return false;
            each(name, std::string_view(bytes.data() + base + offset, size));
        }
        return true;
    }

    bool HasStructures(const std::string& dir) {
        std::error_code ec;
        return !dir.empty() && fs::is_directory(fs::path(dir) / "structures" / "village", ec) &&
               fs::is_directory(fs::path(dir) / "loot_tables", ec);
    }

    bool ExtractPack(const std::string& zipPath, const std::string& target, size_t& kept,
                     std::string& error) {
        std::error_code ec;
        mz_zip_archive archive{};
        if (!mz_zip_reader_init_file(&archive, zipPath.c_str(), 0)) {
            error = "not a zip file";
            return false;
        }
        // Every file of the vanilla packs, by pack, as (path inside the pack, zip index).
        struct Entry {
            std::string rel;
            mz_uint index;
        };
        std::map<std::vector<int>, std::pair<std::string, std::vector<Entry>>> packs;
        std::vector<Entry> definitions;
        const mz_uint count = mz_zip_reader_get_num_files(&archive);
        for (mz_uint i = 0; i < count; i++) {
            mz_zip_archive_file_stat st;
            if (!mz_zip_reader_file_stat(&archive, i, &st) || st.m_is_directory)
                continue;
            std::string name = st.m_filename;
            std::replace(name.begin(), name.end(), '\\', '/');
            // The server's world generation features and their placement rules are kept beside the
            // packs, in definitions/; the world generator reads them from the kept folder.
            for (const char* folder :
                 {"definitions/features/", "definitions/feature_rules/", "definitions/spawn_groups/"}) {
                const size_t def = name.find(folder);
                if (def != std::string::npos && def == name.find("definitions/")) {
                    const std::string rel = name.substr(def + std::strlen("definitions/"));
                    if (Safe(rel))
                        definitions.push_back({rel, i});
                }
            }
            const size_t at = name.find("behavior_packs/");
            if (at == std::string::npos)
                continue;
            const std::string inside = name.substr(at + 15);
            const size_t slash = inside.find('/');
            if (slash == std::string::npos)
                continue;
            const std::string pack = inside.substr(0, slash), rel = inside.substr(slash + 1);
            if (!IsVanillaPack(pack) || !Safe(rel))
                continue;
            auto& slot = packs[PackVersion(pack)];
            slot.first = pack;
            slot.second.push_back({rel, i});
        }
        if (packs.empty()) {
            mz_zip_reader_end(&archive);
            error = "no vanilla behavior pack in it";
            return false;
        }
        const fs::path part = target + ".part";
        fs::remove_all(part, ec);
        fs::create_directories(part, ec);
        kept = 0;
        std::set<std::string> written;
        const auto write = [&](const std::string& rel, std::string_view data) {
            if (!Safe(rel))
                return;
            const fs::path out = part / fs::path(rel);
            fs::create_directories(out.parent_path(), ec);
            std::ofstream f(out, std::ios::binary | std::ios::trunc);
            f.write(data.data(), static_cast<std::streamsize>(data.size()));
            if (written.insert(rel).second)
                kept++;
        };
        // Oldest first, so each newer pack replaces what it changes (the game's pack stack).
        for (auto& [version, pack] : packs) {
            (void)version;
            // Within a pack the loose files win over the packed copies of the same file.
            std::vector<Entry> loose, packed;
            for (const Entry& e : pack.second) {
                if (e.rel == "manifest.json" || e.rel == "manifest_publish.json" ||
                    e.rel == "pack_icon.png" || e.rel.find('/') == std::string::npos)
                    continue;
                (e.rel.starts_with("__brarchive/") ? packed : loose).push_back(e);
            }
            std::set<std::string> looseHere;
            for (const Entry& e : loose)
                looseHere.insert(e.rel);
            for (const Entry& e : packed) {
                if (!e.rel.ends_with(".brarchive"))
                    continue;
                size_t size = 0;
                void* data = mz_zip_reader_extract_to_heap(&archive, e.index, &size, 0);
                if (!data)
                    continue;
                const std::string bytes(static_cast<const char*>(data), size);
                mz_free(data);
                // __brarchive/loot_tables/chests.brarchive holds loot_tables/chests/*.
                std::string folder = e.rel.substr(std::strlen("__brarchive/"));
                folder.resize(folder.size() - std::strlen(".brarchive"));
                ReadArchive(bytes, [&](const std::string& name, std::string_view contents) {
                    const std::string rel = folder + "/" + name;
                    if (!looseHere.contains(rel))
                        write(rel, contents);
                });
            }
            for (const Entry& e : loose) {
                size_t size = 0;
                void* data = mz_zip_reader_extract_to_heap(&archive, e.index, &size, 0);
                if (!data)
                    continue;
                write(e.rel, std::string_view(static_cast<const char*>(data), size));
                mz_free(data);
            }
        }
        // Modern vanilla packs override built-in legacy worldgen definitions.
        for (const Entry& e : definitions) {
            if (written.contains(e.rel))
                continue;
            size_t size = 0;
            void* data = mz_zip_reader_extract_to_heap(&archive, e.index, &size, 0);
            if (!data)
                continue;
            write(e.rel, std::string_view(static_cast<const char*>(data), size));
            mz_free(data);
        }
        mz_zip_reader_end(&archive);
        if (!Complete(part)) {
            fs::remove_all(part, ec);
            error = "the vanilla pack in it has no entities or block shapes";
            return false;
        }
        fs::remove_all(target, ec);
        fs::rename(part, target, ec);
        if (ec) {
            error = "could not move the pack into " + target + ": " + ec.message();
            return false;
        }
        return true;
    }

    std::string Ensure(const std::string&, bool, Refresh) {
        // Legacy API: never read a cached pack or access the network.
        return {};
    }
}
