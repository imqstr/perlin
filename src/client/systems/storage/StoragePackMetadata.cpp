#include "client/systems/storage/CacheStorage.hpp"
#include "util/Strings.hpp"
#include <algorithm>

namespace perlin::storage {
    Inventory ScanWithPackMetadata(const fs::path& data, const std::string& language) {
        auto inventory = Scan(data);
        for (auto& e : inventory.entries) {
            e.isPack = e.key.starts_with("server_packs/") || e.key.starts_with("server_packs_extracted/");
            if (!e.isPack)
                continue;
            e.pack = ReadPackMeta(data / fs::path(std::u8string(e.key.begin(), e.key.end())), language);
        }
        // Encrypted archive icons/translation tables can be unreadable until
        // the server pack is mounted. Only match a unique UUID AND version;
        // different versions/ambiguous extracted copies must not be guessed.
        for (auto& e : inventory.entries) {
            if (!e.key.starts_with("server_packs/") || !e.pack.hasManifest || e.pack.uuid.empty() ||
                e.pack.version.empty())
                continue;
            const Entry* match = nullptr;
            for (const auto& other : inventory.entries) {
                if (!other.key.starts_with("server_packs_extracted/") || !other.pack.hasManifest ||
                    str::Lower(other.pack.uuid) != str::Lower(e.pack.uuid) ||
                    other.pack.version != e.pack.version)
                    continue;
                if (match) {
                    match = nullptr;
                    break;
                }
                match = &other;
            }
            if (!match)
                continue;
            if (!e.pack.hasIcon && match->pack.hasIcon) {
                e.pack.icon = match->pack.icon;
                e.pack.hasIcon = true;
                e.metadataFromExtracted = true;
            }
            const auto dot = e.name.rfind('.');
            if (e.pack.name == e.name || (dot != std::string::npos && e.pack.name == e.name.substr(0, dot))) {
                e.pack.name = match->pack.name;
                e.metadataFromExtracted = true;
            }
            if ((e.pack.description.empty() || e.pack.description == "pack.description") &&
                !match->pack.description.empty()) {
                e.pack.description = match->pack.description;
                e.metadataFromExtracted = true;
            }
        }
        return inventory;
    }
}
