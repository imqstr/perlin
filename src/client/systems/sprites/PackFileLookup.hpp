#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <unordered_map>
#include <unordered_set>

namespace perlin::ui {
    // Extracted server packs are immutable between mount changes. A single
    // directory listing avoids opening each missing image extension and
    // metadata sidecar in every higher-priority pack. Never cache user folders.
    class PackFileLookup {
        struct Listing {
            std::unordered_set<std::string> files;
            bool complete = false;
        };
        uint32_t generation = 0;
        std::unordered_map<std::string, Listing> directories;
        static bool Normalize(std::string& name) {
            for (char& c : name) {
                if (static_cast<unsigned char>(c) >= 128 || c == '~')
                    return false;
                if (c >= 'A' && c <= 'Z')
                    c += 'a' - 'A';
            }
            return !name.empty() && name.back() != ' ' && name.back() != '.';
        }
        static void Read(const std::string& parent, Listing& listing) {
            namespace fs = std::filesystem;
            std::error_code ec;
            fs::directory_iterator it(parent, ec), end;
            if (ec) {
                listing.complete = ec == std::errc::no_such_file_or_directory;
                return;
            }
            for (; it != end; it.increment(ec)) {
                if (ec || listing.files.size() >= 512)
                    return;
                auto name = it->path().filename().string();
                if (!Normalize(name))
                    return;
                listing.files.insert(std::move(name));
            }
            listing.complete = !ec;
        }

    public:
        bool MayExist(uint32_t version, const std::string& root, const std::string& relative) {
            if (version != generation) {
                directories.clear();
                generation = version;
            }
            auto slash = relative.find_last_of("/\\");
            std::string name = relative.substr(slash + 1);
            if (!Normalize(name))
                return true;
            const std::string parent =
                slash == std::string::npos ? root : root + "/" + relative.substr(0, slash);
            if (directories.size() >= 256 && !directories.contains(parent))
                return true;
            auto [it, added] = directories.try_emplace(parent);
            if (added) {
                try {
                    Read(parent, it->second);
                } catch (const std::system_error&) {
                    return true;
                }
            }
            return !it->second.complete || it->second.files.contains(name);
        }
    };
}
