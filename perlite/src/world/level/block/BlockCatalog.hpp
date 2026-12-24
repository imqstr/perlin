#pragma once
#include "world/level/block/Blocks.hpp"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace perlin::server {

    struct ModItemProperties {
        std::string base, displayName, icon;
        float attack = 0, saturation = 0, hardness = -1, resistance = -1;
        int nutrition = 0, light = -1;
        std::vector<uint8_t> ItemComponents(const struct CatalogItem& item) const;
        std::vector<uint8_t> BlockProperties() const;
    };

    struct CatalogItem {
        std::string name;
        int16_t networkId = 0;
        int32_t blockHash = 0;
        int32_t version = 0;
        bool componentBased = false;

        bool block = true;
        int maxStack = 0;
        int maxDurability = -1;
        std::shared_ptr<const ModItemProperties> custom;
    };

    // A creative entry is a stack variant, not just an item registry id.
    struct CreativeItemEntry {
        int16_t networkId = 0;
        uint16_t meta = 0;
    };

    class BlockCatalog {
    public:
        static BlockCatalog& Instance();

        bool Load(const std::string& blockStatesPath, const std::string& itemNamesPath, std::string& error,
                  const std::string& extraItemsPath = {});

        void LoadBuiltin();
        void UseVanillaItems(const std::vector<CatalogItem>& vanilla);
        bool Loaded() const {
            return !items.empty();
        }
        bool FromFiles() const {
            return fromFiles;
        }

        const std::vector<CatalogItem>& Items() const {
            return items;
        }
        const CatalogItem* ItemById(int16_t id) const;
        const CatalogItem* ItemByBlockHash(int32_t hash) const;
        const CatalogItem* ItemByName(const std::string& name) const;

        uint16_t RegistryId(int32_t hash) const;

        void SetCreativeEntries(std::vector<CreativeItemEntry> entries) {
            creativeEntries = std::move(entries);
            creativeEntriesSet = true;
        }
        std::optional<CreativeItemEntry> CreativeEntry(uint32_t entryId) const;
        uint32_t CreativeEntryOf(int16_t networkId, std::optional<uint16_t> meta = std::nullopt) const;
        // Legacy catalog aux values select particular block states (e.g. mushroom faces).
        int32_t BlockHashForItem(const CatalogItem& item, uint16_t meta) const;
        // Some item identifiers have a different block identifier (seeds, signs, redstone).
        // This is a world placement lookup, not the item packet block-runtime field.
        uint16_t PlacementBlockForItem(const CatalogItem& item, uint16_t meta) const;

        uint16_t DefaultBlock(const std::string& name) const;
        uint16_t Resolve(std::string_view state) const;
        std::string StateText(uint16_t id) const;
        bool KnownHash(int32_t hash) const {
            return states.contains(hash);
        }
        bool Knows(const std::string& fullName) const {
            return defaultByName.contains(fullName) || aliases.contains(fullName);
        }
        // A name that stands for another block or item (content mods' blocks and items, simulated as
        // their base). Thread-safe to read once registered before use.
        void Alias(const std::string& name, const std::string& target);
        void ClearContentAliases();
        bool RegisterContent(CatalogItem item);
        void LockContent() {
            contentLocked = true;
        }
        bool ContentLocked() const {
            return contentLocked;
        }
        void RemoveContent(const std::string& name);
        void Unalias(const std::string& name);
        std::string Unaliased(const std::string& name) const;
        size_t StateCount() const {
            return states.size();
        }

        static std::string FindFile(const std::string& dir, const std::string& name);

    private:
        struct State {
            std::string name;
            StateList list;
            size_t order = 0;
        };
        void BuildItems(const std::vector<std::string>& names,
                        const std::unordered_map<std::string, int32_t>& defaultHash);
        std::unordered_map<int32_t, State> states;
        std::vector<CatalogItem> items;
        std::vector<CreativeItemEntry> creativeEntries;
        bool creativeEntriesSet = false;
        std::unordered_map<std::string, int32_t> defaultByName;
        std::unordered_map<std::string, std::string> aliases;
        std::unordered_map<int16_t, size_t> byId;
        std::unordered_map<int32_t, size_t> byHash;
        std::unordered_map<std::string, size_t> byName;
        bool fromFiles = false, contentLocked = false;
        mutable std::mutex resolveMutex;
        mutable std::unordered_map<std::string, uint16_t> resolved;
        mutable std::unordered_map<std::string, std::vector<int32_t>> hashesByName;
    };
}
