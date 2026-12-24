#include "world/level/block/BlockCatalog.hpp"

#include "util/Json.hpp"
#include "util/Log.hpp"
#include "util/Nbt.hpp"
#include "util/FileIo.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>

#ifndef PERLITE_DATA_DIR
#define PERLITE_DATA_DIR ""
#endif

namespace perlin::server {
    namespace fs = std::filesystem;

    BlockCatalog& BlockCatalog::Instance() {
        static BlockCatalog catalog;
        return catalog;
    }

    std::string BlockCatalog::FindFile(const std::string& dir, const std::string& name) {
        std::error_code ec;
        const char* env = std::getenv("PERLITE_DATA");
        for (const std::string& base : {dir, env ? std::string(env) : std::string(), std::string("data"),
                                        std::string(PERLITE_DATA_DIR), std::string("../data")}) {
            if (base.empty())
                continue;
            for (const char* sub : {"", "blocks", "items", "data/blocks", "data/items"}) {
                const fs::path p = fs::path(base) / sub / name;
                if (fs::is_regular_file(p, ec))
                    return p.string();
            }
        }
        return {};
    }

    const CatalogItem* BlockCatalog::ItemById(int16_t id) const {
        const auto it = byId.find(id);
        return it == byId.end() ? nullptr : &items[it->second];
    }
    const CatalogItem* BlockCatalog::ItemByBlockHash(int32_t hash) const {
        const auto it = byHash.find(hash);
        return it == byHash.end() ? nullptr : &items[it->second];
    }
    std::vector<uint8_t> ModItemProperties::ItemComponents(const CatalogItem& item) const {
        nbt::Writer w;
        w.BeginRoot();
        w.PutString("name", item.name);
        w.PutInt("id", item.networkId);
        w.BeginCompound("components");
        w.BeginCompound("minecraft:display_name");
        w.PutString("value", displayName.empty() ? item.name : displayName);
        w.EndCompound();
        w.BeginCompound("minecraft:icon");
        w.PutString("texture", icon.empty() ? base.substr(base.find(':') + 1) : icon);
        w.EndCompound();
        if (item.block) {
            w.BeginCompound("minecraft:block_placer");
            w.PutString("block", item.name);
            w.EndCompound();
        }
        if (item.maxDurability > 0) {
            w.BeginCompound("minecraft:durability");
            w.PutInt("max_durability", item.maxDurability);
            w.EndCompound();
        }
        if (nutrition > 0) {
            w.BeginCompound("minecraft:food");
            w.PutInt("nutrition", nutrition);
            w.PutFloat("saturation_modifier", saturation);
            w.EndCompound();
        }
        w.BeginCompound("item_properties");
        w.PutInt("max_stack_size", item.maxStack);
        w.PutFloat("damage", attack);
        w.EndCompound();
        w.EndCompound();
        w.EndCompound();
        return std::move(w.Bytes());
    }

    std::vector<uint8_t> ModItemProperties::BlockProperties() const {
        nbt::Writer w;
        w.BeginRoot();
        w.BeginCompound("components");
        if (hardness >= 0) {
            w.BeginCompound("minecraft:destructible_by_mining");
            w.PutFloat("value", hardness);
            w.EndCompound();
        }
        if (light >= 0)
            w.PutInt("minecraft:light_emission", light);
        w.BeginCompound("minecraft:material_instances");
        w.BeginCompound("*");
        w.PutString("texture", icon.empty() ? base.substr(base.find(':') + 1) : icon);
        w.PutString("render_method", "opaque");
        w.EndCompound();
        w.EndCompound();
        w.EndCompound();
        w.EndCompound();
        return std::move(w.Bytes());
    }

    void BlockCatalog::ClearContentAliases() {
        contentLocked = false;
        while (!items.empty() && items.back().custom)
            RemoveContent(items.back().name);
        aliases.clear();
    }

    void BlockCatalog::RemoveContent(const std::string& name) {
        const auto it = byName.find(name);
        if (contentLocked || it == byName.end() || !items[it->second].custom)
            return;
        const auto index = it->second;
        auto& item = items[index];
        if (item.block) {
            states.erase(item.blockHash);
            defaultByName.erase(item.name);
            byHash.erase(item.blockHash);
            hashesByName.clear();
            resolved.clear();
        }
        byId.erase(item.networkId);
        byName.erase(it);
        if (index != items.size() - 1) {
            item = std::move(items.back());
            byId[item.networkId] = byName[item.name] = index;
            if (item.block)
                byHash[item.blockHash] = index;
        }
        items.pop_back();
    }

    bool BlockCatalog::RegisterContent(CatalogItem item) {
        if (contentLocked || !item.custom || item.name.starts_with("minecraft:") || !item.name.contains(':'))
            return false;
        const auto* old = ItemByName(item.name);
        if (old && (!old->custom || old->block != item.block))
            return false;
        if (!old && Knows(item.name))
            return false;
        if (item.block) {
            item.blockHash = BlockNetworkHash(item.name, {});
            if (!old && (states.contains(item.blockHash) || byHash.contains(item.blockHash)))
                return false;
        } else
            item.blockHash = 0;
        uint32_t hash = 2166136261u;
        for (unsigned char ch : item.name)
            hash = (hash ^ ch) * 16777619u;
        item.networkId = old ? old->networkId : static_cast<int16_t>(8192 + hash % 24576);
        if (!old) {
            int attempts = 0;
            while (byId.contains(item.networkId)) {
                if (++attempts >= 24576)
                    return false;
                item.networkId = item.networkId == 32767 ? 8192 : item.networkId + 1;
            }
        }
        item.componentBased = true;
        item.version = 1;
        if (old)
            RemoveContent(item.name);
        if (item.block) {
            states[item.blockHash] = {item.name, {}};
            defaultByName[item.name] = item.blockHash;
            byHash[item.blockHash] = items.size();
            resolved.clear();
            hashesByName.clear();
        }
        byName[item.name] = byId[item.networkId] = items.size();
        items.push_back(std::move(item));
        return true;
    }

    void BlockCatalog::Alias(const std::string& name, const std::string& target) {
        aliases[name] = target;
    }
    void BlockCatalog::Unalias(const std::string& name) {
        aliases.erase(name);
    }
    std::string BlockCatalog::Unaliased(const std::string& name) const {
        const auto it = aliases.find(name);
        return it == aliases.end() ? name : it->second;
    }

    const CatalogItem* BlockCatalog::ItemByName(const std::string& nameIn) const {
        const std::string& name = aliases.empty() ? nameIn : Unaliased(nameIn);
        const auto it = byName.find(name);
        return it == byName.end() ? nullptr : &items[it->second];
    }

    std::optional<CreativeItemEntry> BlockCatalog::CreativeEntry(uint32_t entryId) const {
        // Standalone inventory tests can use the local registry before a creative packet is built.
        if (!creativeEntriesSet) {
            if (entryId == 0 || entryId > UINT16_MAX)
                return std::nullopt;
            const auto id = static_cast<int16_t>(static_cast<uint16_t>(entryId));
            if (ItemById(id))
                return CreativeItemEntry{id, 0};
            return std::nullopt;
        }
        if (entryId == 0 || entryId > creativeEntries.size())
            return std::nullopt;
        return creativeEntries[entryId - 1];
    }

    uint32_t BlockCatalog::CreativeEntryOf(int16_t networkId, std::optional<uint16_t> meta) const {
        if (!creativeEntriesSet)
            return ItemById(networkId) && (!meta || *meta == 0) ? static_cast<uint16_t>(networkId) : 0;
        for (size_t i = 0; i < creativeEntries.size(); ++i) {
            const auto& entry = creativeEntries[i];
            if (entry.networkId == networkId && (!meta || entry.meta == *meta))
                return static_cast<uint32_t>(i + 1);
        }
        return 0;
    }

    int32_t BlockCatalog::BlockHashForItem(const CatalogItem& item, uint16_t meta) const {
        if (!item.block || meta == 0)
            return item.blockHash;
        const std::string& name = item.name;
        // Resolve only the explicit legacy block aux variants present in the BDS catalog.
        const char* property = nullptr;
        if (name == "minecraft:brown_mushroom_block" || name == "minecraft:red_mushroom_block")
            property = "huge_mushroom_bits";
        else if (name == "minecraft:dropper" || name == "minecraft:dispenser" || name == "minecraft:piston" ||
                 name == "minecraft:sticky_piston")
            property = "facing_direction";
        if (!property)
            return item.blockHash;
        // Start with the default state's other properties (e.g. triggered_bit = false).
        const auto base = states.find(item.blockHash);
        if (base == states.end())
            return item.blockHash;
        StateList desired = base->second.list;
        for (auto& [key, value] : desired) {
            if (key != property)
                continue;
            value = static_cast<int32_t>(meta);
            const int32_t hash = BlockNetworkHash(name, desired);
            return KnownHash(hash) ? hash : item.blockHash;
        }
        return item.blockHash;
    }

    uint16_t BlockCatalog::PlacementBlockForItem(const CatalogItem& item, uint16_t meta) const {
        const std::string& name = item.name;
        // Harvested wheat and beetroot are items, not their growing crop blocks.
        if (name == "minecraft:wheat" || name == "minecraft:beetroot")
            return BlockRegistry::kAir;
        static const std::unordered_map<std::string, std::string> placed = {
            {"minecraft:wheat_seeds", "minecraft:wheat"},
            {"minecraft:beetroot_seeds", "minecraft:beetroot"},
            {"minecraft:carrot", "minecraft:carrots"},
            {"minecraft:potato", "minecraft:potatoes"},
            {"minecraft:melon_seeds", "minecraft:melon_stem"},
            {"minecraft:pumpkin_seeds", "minecraft:pumpkin_stem"},
            {"minecraft:torchflower_seeds", "minecraft:torchflower_crop"},
            {"minecraft:pitcher_pod", "minecraft:pitcher_crop"},
            {"minecraft:sweet_berries", "minecraft:sweet_berry_bush"},
            {"minecraft:redstone", "minecraft:redstone_wire"},
            {"minecraft:sugar_cane", "minecraft:reeds"},
            {"minecraft:repeater", "minecraft:unpowered_repeater"},
            {"minecraft:comparator", "minecraft:unpowered_comparator"},
            {"minecraft:string", "minecraft:trip_wire"},
            {"minecraft:cocoa_beans", "minecraft:cocoa"},
            {"minecraft:oak_sign", "minecraft:standing_sign"},
            {"minecraft:dark_oak_sign", "minecraft:darkoak_standing_sign"}};
        auto known = [&](const std::string& block) -> uint16_t {
            const auto it = defaultByName.find(block);
            return it == defaultByName.end() ? BlockRegistry::kAir : RegistryId(it->second);
        };
        if (const auto it = placed.find(name); it != placed.end())
            return known(it->second);
        if (name.ends_with("_sign") && !name.ends_with("_hanging_sign") &&
            !name.ends_with("_standing_sign") && !name.ends_with("_wall_sign")) {
            if (auto id = known(name.substr(0, name.size() - 5) + "_standing_sign");
                id != BlockRegistry::kAir)
                return id;
        }
        return item.block ? RegistryId(BlockHashForItem(item, meta)) : BlockRegistry::kAir;
    }

    uint16_t BlockCatalog::RegistryId(int32_t hash) const {
        const auto it = states.find(hash);
        if (it == states.end())
            return BlockRegistry::kAir;
        return BlockRegistry::Instance().Intern(it->second.name, it->second.list);
    }

    uint16_t BlockCatalog::DefaultBlock(const std::string& name) const {
        const std::string full = Unaliased(!name.contains(':') ? "minecraft:" + name : name);
        if (const auto it = defaultByName.find(full); it != defaultByName.end())
            return RegistryId(it->second);
        return BlockRegistry::Instance().Intern(full);
    }

    namespace {
        std::string ValueText(const StateValue& v) {
            if (const bool* b = std::get_if<bool>(&v))
                return *b ? "true" : "false";
            if (const int32_t* i = std::get_if<int32_t>(&v))
                return std::to_string(*i);
            return std::get<std::string>(v);
        }
    }

    std::string BlockCatalog::StateText(uint16_t id) const {
        const BlockRegistry& r = BlockRegistry::Instance();
        const auto it = states.find(r.Hash(id));
        if (it == states.end())
            return r.Name(id) + "[]";
        std::string out = it->second.name + "[";
        bool first = true;
        for (const auto& [k, v] : it->second.list) {
            if (!first)
                out += ',';
            first = false;
            out += k + "=" + ValueText(v);
        }
        return out + "]";
    }

    uint16_t BlockCatalog::Resolve(std::string_view text) const {
        std::lock_guard lock(resolveMutex);
        const std::string key(text);
        if (const auto it = resolved.find(key); it != resolved.end())
            return it->second;
        if (hashesByName.empty()) {
            for (const auto& [hash, state] : states)
                hashesByName[state.name].push_back(hash);
            for (auto& [_, hashes] : hashesByName)
                std::ranges::sort(hashes, {}, [&](int32_t hash) {
                    return states.at(hash).order;
                });
        }
        const size_t open = key.find('[');
        std::string name = key.substr(0, open);
        if (!name.contains(':'))
            name = "minecraft:" + name;
        std::vector<std::pair<std::string, std::string>> want;
        if (open != std::string::npos) {
            const std::string body = key.substr(open + 1, key.size() - open - 2);
            size_t a = 0;
            while (a < body.size()) {
                size_t b = body.find(',', a);
                if (b == std::string::npos)
                    b = body.size();
                const std::string part = body.substr(a, b - a);
                if (const size_t eq = part.find('='); eq != std::string::npos)
                    want.emplace_back(part.substr(0, eq), part.substr(eq + 1));
                a = b + 1;
            }
        }
        uint16_t id = 0;
        int bestScore = -1;
        int32_t bestHash = 0;
        const int32_t fallback = defaultByName.contains(name) ? defaultByName.at(name) : 0;
        if (const auto it = hashesByName.find(name); it != hashesByName.end()) {
            for (const int32_t hash : it->second) {
                const State& s = states.at(hash);
                int score = 0;
                for (const auto& [k, v] : want)
                    for (const auto& [sk, sv] : s.list)
                        if (sk == k && ValueText(sv) == v)
                            score += 2;
                if (hash == fallback)
                    score += 1;
                if (score > bestScore) {
                    bestScore = score;
                    bestHash = hash;
                }
            }
        }
        id = bestScore >= 0 ? RegistryId(bestHash) : DefaultBlock(name);
        resolved.emplace(key, id);
        return id;
    }

    namespace {

        bool IsTechnicalBlock(const std::string& n) {
            static const char* const exact[] = {"glowingobsidian",
                                                "netherreactor",
                                                "info_update",
                                                "info_update2",
                                                "reserved6",
                                                "invisible_bedrock",
                                                "moving_block",
                                                "allow",
                                                "deny",
                                                "border_block",
                                                "camera",
                                                "flowing_water",
                                                "flowing_lava",
                                                "unlit_redstone_torch",
                                                "lit_pumpkin",
                                                "wall_sign",
                                                "standing_sign",
                                                "standing_banner",
                                                "wall_banner",
                                                "piston_arm_collision",
                                                "sticky_piston_arm_collision",
                                                "unpowered_repeater",
                                                "powered_repeater",
                                                "unpowered_comparator",
                                                "powered_comparator",
                                                "lit_redstone_lamp",
                                                "lit_furnace",
                                                "lit_blast_furnace",
                                                "lit_smoker",
                                                "lit_redstone_ore",
                                                "lit_deepslate_redstone_ore",
                                                "water",
                                                "lava",
                                                "fire",
                                                "soul_fire",
                                                "portal",
                                                "end_portal",
                                                "end_gateway",
                                                "bubble_column",
                                                "light_block"};
            for (const char* e : exact)
                if (n == e)
                    return true;
            const auto ends = [&](const char* s) {
                const std::string x = s;
                return n.size() >= x.size() && n.compare(n.size() - x.size(), x.size(), x) == 0;
            };
            return ends("_wall_sign") || ends("_standing_sign");
        }
    }

    void BlockCatalog::BuildItems(const std::vector<std::string>& names,
                                  const std::unordered_map<std::string, int32_t>& defaultHash) {
        items.clear();
        creativeEntries.clear();
        creativeEntriesSet = false;
        byId.clear();
        byHash.clear();
        byName.clear();
        std::vector<std::string> sorted = names;
        std::ranges::sort(sorted);
        sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
        for (const std::string& name : sorted) {
            const auto it = defaultHash.find("minecraft:" + name);
            if (it == defaultHash.end() || name == "air" || IsTechnicalBlock(name))
                continue;
            CatalogItem item;
            item.name = "minecraft:" + name;
            item.networkId = static_cast<int16_t>(items.size() + 1);
            item.blockHash = it->second;
            byId[item.networkId] = items.size();
            byHash[item.blockHash] = items.size();
            byName[item.name] = items.size();
            items.push_back(std::move(item));
        }
    }

    void BlockCatalog::UseVanillaItems(const std::vector<CatalogItem>& vanilla) {
        items.clear();
        creativeEntries.clear();
        creativeEntriesSet = false;
        byId.clear();
        byHash.clear();
        byName.clear();
        for (const CatalogItem& source : vanilla) {
            if (source.name == "minecraft:air" || source.networkId == 0 || byId.contains(source.networkId))
                continue;
            CatalogItem item = source;
            const auto block = defaultByName.find(item.name);
            item.block = block != defaultByName.end();
            item.blockHash = item.block ? block->second : 0;
            byId[item.networkId] = items.size();
            if (item.block && !byHash.contains(item.blockHash))
                byHash[item.blockHash] = items.size();
            byName[item.name] = items.size();
            items.push_back(std::move(item));
        }
    }

    bool BlockCatalog::Load(const std::string& blockStatesPath, const std::string& itemNamesPath,
                            std::string& error, const std::string& extraItemsPath) {
        std::string statesText;
        if (!file::Read(blockStatesPath, statesText)) {
            error = "cannot read " + blockStatesPath;
            return false;
        }
        std::string parseError;
        const auto document = json::Document::Parse(statesText, false, &parseError);
        const json::View root = json::Root(document);
        if (!document || !root.isArray()) {
            error = blockStatesPath + ": " + (parseError.empty() ? "not an array" : parseError);
            return false;
        }
        states.clear();
        resolved.clear();
        hashesByName.clear();
        std::unordered_map<std::string, int32_t> defaultHash;
        states.reserve(root.size());
        for (json::View entry : root.items()) {
            const std::string name = entry[1].str();
            if (name.empty())
                continue;
            const int32_t hash = static_cast<int32_t>(entry[0].int64());
            State s;
            s.name = name;

            for (const auto& [key, v] : entry[2].members()) {
                const std::string type = v[0].str();
                if (type == "b")
                    s.list.emplace_back(key, StateValue(v[1].int64() != 0));
                else if (type == "i")
                    s.list.emplace_back(key, StateValue(static_cast<int32_t>(v[1].int64())));
                else
                    s.list.emplace_back(key, StateValue(v[1].str()));
            }

            defaultHash.emplace(name, hash);
            s.order = states.size();
            states.emplace(hash, std::move(s));
        }
        std::vector<std::string> names;
        std::ifstream map(itemNamesPath);
        std::string line;
        while (std::getline(map, line)) {
            if (line.empty() || line[0] == '#')
                continue;

            const size_t tab = line.find('\t');
            if (tab == std::string::npos)
                continue;
            const std::string name = line.substr(0, tab);
            const size_t next = line.find('\t', tab + 1);
            const std::string hardness =
                line.substr(tab + 1, next == std::string::npos ? std::string::npos : next - tab - 1);
            if (hardness == "-1" && name != "bedrock" && name != "barrier")
                continue;
            if (IsTechnicalBlock(name))
                continue;
            names.push_back(name);
        }
        if (names.empty()) {

            for (const auto& [n, h] : defaultHash)
                names.push_back(n.substr(10));
        }
        defaultByName = defaultHash;
        BuildItems(names, defaultHash);
        if (!extraItemsPath.empty()) {
            std::ifstream extra(extraItemsPath);
            std::string item;
            while (std::getline(extra, item)) {
                while (!item.empty() && (item.back() == '\r' || item.back() == ' '))
                    item.pop_back();
                if (item.empty() || item[0] == '#' || byName.contains("minecraft:" + item))
                    continue;
                CatalogItem entry;
                entry.name = "minecraft:" + item;
                entry.networkId = static_cast<int16_t>(items.size() + 1);
                entry.block = false;
                byId[entry.networkId] = items.size();
                byName[entry.name] = items.size();
                items.push_back(std::move(entry));
            }
        }
        fromFiles = true;
        return !items.empty();
    }

    void BlockCatalog::LoadBuiltin() {
        static const char* const kNames[] = {"stone",         "granite",
                                             "diorite",       "andesite",
                                             "cobblestone",   "mossy_cobblestone",
                                             "dirt",          "grass_block",
                                             "sand",          "gravel",
                                             "oak_planks",    "spruce_planks",
                                             "birch_planks",  "jungle_planks",
                                             "acacia_planks", "dark_oak_planks",
                                             "glass",         "bricks",
                                             "stone_bricks",  "sandstone",
                                             "obsidian",      "bedrock",
                                             "white_wool",    "orange_wool",
                                             "red_wool",      "blue_wool",
                                             "black_wool",    "gold_block",
                                             "iron_block",    "diamond_block",
                                             "emerald_block", "coal_block",
                                             "bookshelf",     "glowstone",
                                             "netherrack",    "snow",
                                             "clay",          "pumpkin",
                                             "melon_block",   "sea_lantern",
                                             "quartz_block",  "prismarine"};
        states.clear();
        resolved.clear();
        hashesByName.clear();
        std::unordered_map<std::string, int32_t> defaultHash;
        std::vector<std::string> names;
        for (const char* n : kNames) {
            const std::string full = std::string("minecraft:") + n;
            const int32_t hash = BlockNetworkHash(full, {});
            State s;
            s.name = full;
            states.emplace(hash, std::move(s));
            defaultHash.emplace(full, hash);
            names.push_back(n);
        }
        defaultByName = defaultHash;
        BuildItems(names, defaultHash);
        fromFiles = false;
    }
}
