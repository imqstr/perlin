#include "world/level/block/BlockCatalog.hpp"

#include "util/Nbt.hpp"
#include "server/vanilla/BedrockData.hpp"
#include "util/FileIo.hpp"
#include "world/level/block/Harvest.hpp"

#include <cstdlib>
#include <utility>

#ifndef PERLITE_DATA_DIR
#define PERLITE_DATA_DIR ""
#endif

namespace perlin::server {
    namespace fs = std::filesystem;

    BlockCatalog& BlockCatalog::Instance() {
        static BlockCatalog catalog;
        return catalog;
    }

    fs::path BlockCatalog::FindBlockData(const std::string& dataDir) {
        std::error_code ec;
        const char* env = std::getenv("PERLITE_DATA");
        for (const std::string& base : {dataDir, env ? std::string(env) : std::string(), std::string("data"),
                                        std::string(PERLITE_DATA_DIR), std::string("../data")}) {
            if (base.empty())
                continue;
            for (const char* sub : {"", "blocks", "data/blocks"}) {
                const fs::path dir = fs::path(base) / sub;
                if (fs::is_regular_file(dir / "block_states.json", ec))
                    return dir;
            }
        }
        return {};
    }

    bool BlockCatalog::Load(const std::string& dataDir, std::string& error) {
        BlockRegistry& registry = BlockRegistry::Instance();
        if (!registry.Loaded()) {
            const fs::path dir = FindBlockData(dataDir);
            std::string states, versions, harvest;
            if (dir.empty() || !file::Read(dir / "block_states.json", states) ||
                !file::Read(dir / "block_versions.json", versions) ||
                !file::Read(dir / "block_destroy.tsv", harvest)) {
                error = "no block data: set block_data_dir to the folder with block_states.json, "
                        "block_versions.json and block_destroy.tsv";
                return false;
            }
            if (!registry.Load(states, versions)) {
                error = "the block data in " + dir.string() + " cannot be read";
                return false;
            }
            blocks::LoadHarvest(harvest);
        }
        BedrockData& vanilla = BedrockData::Instance();
        if (!vanilla.Load(error))
            return false;
        UseVanillaItems(vanilla.Items());
        return true;
    }

    std::optional<uint16_t> BlockCatalog::KnownId(int32_t hash) const {
        const auto& registry = BlockRegistry::Instance();
        const auto id = registry.Lookup(hash);
        if (!id || (!registry.Current(*id) && !ItemByBlockHash(hash)))
            return std::nullopt;
        return id;
    }

    std::optional<uint16_t> BlockCatalog::BlockOf(const std::string& fullName) const {
        if (const auto vanilla = BlockRegistry::Instance().Default(fullName))
            return vanilla;
        const auto it = byName.find(fullName);
        if (it == byName.end() || !items[it->second].block)
            return std::nullopt;
        return BlockRegistry::Instance().Lookup(items[it->second].blockHash);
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
            byHash.erase(item.blockHash);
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
        item.blockHash =
            item.block ? BlockRegistry::Instance().Hash(BlockRegistry::Instance().Intern(item.name)) : 0;
        if (!old && byHash.contains(item.blockHash))
            return false;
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
            byHash[item.blockHash] = items.size();
            resolved.clear();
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
        StateList desired = BlockRegistry::Instance().States(RegistryId(item.blockHash));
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
        auto known = [&](const std::string& block) {
            return BlockOf(block).value_or(BlockRegistry::kAir);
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
        return KnownId(hash).value_or(BlockRegistry::kAir);
    }

    uint16_t BlockCatalog::DefaultBlock(const std::string& name) const {
        const std::string full = Unaliased(!name.contains(':') ? "minecraft:" + name : name);
        const auto known = BlockOf(full);
        return known ? *known : BlockRegistry::Instance().Intern(full);
    }

    std::string BlockCatalog::StateText(uint16_t id) const {
        const BlockRegistry& registry = BlockRegistry::Instance();
        std::string out = registry.Name(id) + "[";
        bool first = true;
        for (const auto& [key, value] : registry.States(id)) {
            if (!first)
                out += ',';
            first = false;
            out += key + "=" + perlin::StateText(value);
        }
        return out + "]";
    }

    uint16_t BlockCatalog::Resolve(std::string_view text) const {
        std::lock_guard lock(resolveMutex);
        const std::string key(text);
        if (const auto it = resolved.find(key); it != resolved.end())
            return it->second;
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
        const BlockRegistry& registry = BlockRegistry::Instance();
        const uint16_t fallback = DefaultBlock(name);
        uint16_t best = fallback;
        int bestScore = -1;
        for (const uint16_t id : registry.GameStates(name)) {
            if (!registry.Current(id))
                continue;
            int score = id == fallback ? 1 : 0;
            for (const auto& [k, v] : want)
                if (const StateValue* value = registry.State(id, k); value && perlin::StateText(*value) == v)
                    score += 2;
            if (score > bestScore) {
                bestScore = score;
                best = id;
            }
        }
        resolved.emplace(key, best);
        return best;
    }

    void BlockCatalog::UseVanillaItems(const std::vector<CatalogItem>& vanilla) {
        items.clear();
        creativeEntries.clear();
        creativeEntriesSet = false;
        byId.clear();
        byHash.clear();
        byName.clear();
        const BlockRegistry& registry = BlockRegistry::Instance();
        for (const CatalogItem& source : vanilla) {
            if (source.name == "minecraft:air" || source.networkId == 0 || byId.contains(source.networkId))
                continue;
            CatalogItem item = source;
            const auto block = registry.Default(item.name);
            item.block = block.has_value();
            item.blockHash = block ? registry.Hash(*block) : 0;
            byId[item.networkId] = items.size();
            if (item.block && !byHash.contains(item.blockHash))
                byHash[item.blockHash] = items.size();
            byName[item.name] = items.size();
            items.push_back(std::move(item));
        }
    }
}
