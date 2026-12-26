#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "client/systems/multiplayer/ItemDamage.hpp"
#include "client/systems/multiplayer/bedrock/inventory/Actions.hpp"
#include "client/systems/text/ChatFormat.hpp"
#include "world/level/block/BlockPalette.hpp"
#include "util/Log.hpp"
#include "util/Nbt.hpp"
#include <algorithm>
#include <cstring>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace perlin {
    using namespace proto;
    namespace {
        constexpr size_t kMaxFallbackStringLength = 256;
        constexpr int kItemNamesProtocol = 2259;
        constexpr std::pair<int16_t, std::string_view> kVanillaItemNames[] = {
#include "VanillaItemNames2259.inc"
        };

        // Unlike the structured parser, the fallback scan accepts a partial
        // value if the input ends before the fifth byte or a terminator.
        size_t ReadFallbackVarInt(const std::vector<uint8_t>& bytes, size_t& offset) {
            constexpr int kMaxBytes = 5;
            size_t value = 0;
            for (int i = 0; offset < bytes.size() && i < kMaxBytes; ++i) {
                const uint8_t byte = bytes[offset++];
                value |= static_cast<size_t>(byte & 0x7f) << (7 * i);
                if (!(byte & 0x80))
                    break;
            }
            return value;
        }

        bool FindNbtInt(const std::vector<uint8_t>& nbt, const char* name, int& out) {
            const size_t nameLength = std::strlen(name);
            for (size_t i = 0; i + nameLength + 3 <= nbt.size(); i++) {
                if (nbt[i] != nbt::Int)
                    continue;
                if (i + 3 + nameLength + 4 <= nbt.size() && nbt[i + 1] == nameLength && nbt[i + 2] == 0 &&
                    std::memcmp(&nbt[i + 3], name, nameLength) == 0) {
                    int32_t value;
                    std::memcpy(&value, &nbt[i + 3 + nameLength], 4);
                    out = value;
                    return true;
                }
                if (i + 2 + nameLength < nbt.size() && nbt[i + 1] == nameLength &&
                    std::memcmp(&nbt[i + 2], name, nameLength) == 0) {
                    size_t offset = i + 2 + nameLength;
                    const auto raw = static_cast<uint32_t>(ReadFallbackVarInt(nbt, offset));
                    out = static_cast<int>((raw >> 1) ^ (~(raw & 1) + 1));
                    return true;
                }
            }
            return false;
        }

        bool FindNbtString(const std::vector<uint8_t>& nbt, const char* name, std::string& out) {
            const size_t nameLength = std::strlen(name);
            for (size_t i = 0; i + nameLength + 4 <= nbt.size(); i++) {
                if (nbt[i] != nbt::String)
                    continue;
                size_t offset = 0;
                if (nbt[i + 1] == nameLength && nbt[i + 2] == 0 &&
                    std::memcmp(&nbt[i + 3], name, nameLength) == 0)
                    offset = i + 3 + nameLength;
                else if (nbt[i + 1] == nameLength && std::memcmp(&nbt[i + 2], name, nameLength) == 0)
                    offset = i + 2 + nameLength;
                else
                    continue;
                size_t length = 0;
                if (offset + 2 <= nbt.size() && nbt[i + 2] == 0 && nbt[i + 1] == nameLength) {
                    length = nbt[offset] | (static_cast<size_t>(nbt[offset + 1]) << 8);
                    offset += 2;
                } else {
                    length = ReadFallbackVarInt(nbt, offset);
                }
                if (length == 0 || offset + length > nbt.size() || length > kMaxFallbackStringLength)
                    continue;
                out.assign(reinterpret_cast<const char*>(&nbt[offset]), length);
                return true;
            }
            return false;
        }

        bool Contains(const std::vector<uint8_t>& bytes, std::string_view text) {
            return std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()).contains(text);
        }

    }

    void bedrock::InventoryState::SeedVanillaItemNames() {
        if (game.Connection().Protocol() != kItemNamesProtocol)
            return;
        // A server can list only the entries it changes. Preserve registrations
        // received before StartGame, including its custom block item IDs.
        std::unordered_set<std::string_view> named;
        named.reserve(itemNames.size());
        for (const auto& [id, name] : itemNames)
            named.insert(name);
        for (const auto& [id, name] : kVanillaItemNames)
            if (!named.contains(name))
                itemNames.try_emplace(id, name);
        SyncShieldItem();
    }

    void bedrock::InventoryState::RegisterItemNames(std::span<const ItemstatesEntry> entries) {
        const bool usesVanillaTable = game.Connection().Protocol() == kItemNamesProtocol;
        const bool hasVanilla = std::ranges::any_of(entries, [](const ItemstatesEntry& entry) {
            return entry.name.starts_with("minecraft:");
        });
        if (usesVanillaTable) {
            // An explicit ID overrides the default even when the name moves to
            // another slot. A registry update leaves unrelated entries intact.
            std::unordered_map<std::string_view, int16_t> assigned;
            assigned.reserve(entries.size());
            for (const auto& entry : entries)
                assigned.try_emplace(entry.name, entry.runtimeId);
            std::erase_if(itemNames, [&](const auto& current) {
                const auto at = assigned.find(current.second);
                return at != assigned.end() && at->second != current.first;
            });
        } else if (hasVanilla) {
            // Legacy servers supply the shield ID in their vanilla registry.
            std::erase_if(itemNames, [](const auto& entry) {
                return entry.second == "minecraft:shield";
            });
        }
        for (const auto& entry : entries)
            itemNames.insert_or_assign(entry.runtimeId, entry.name);
        if (usesVanillaTable || hasVanilla)
            SyncShieldItem();
    }

    void bedrock::InventoryState::SyncShieldItem() {
        const auto shield = std::ranges::find_if(itemNames, [](const auto& entry) {
            return entry.second == "minecraft:shield";
        });
        const int id = shield == itemNames.end() ? -1 : shield->first;
        game.Connection().SetShieldItem(id);
        net::context::UpdateBoundShieldItemID(id);
        net::context::SetShieldItemID(id);
    }

    session::ItemStackInfo bedrock::InventoryState::ConvertItemStack(const ItemV4& raw) {
        session::ItemStackInfo info;
        if (raw.networkId == 0 || raw.count == 0)
            return info;
        auto it = itemNames.find(raw.networkId);
        info.name = it == itemNames.end() ? std::string("minecraft:unknown") : it->second;
        if (it == itemNames.end()) {
            static std::set<int> reported;
            if (reported.insert(raw.networkId).second)
                Log("items", "unknown network id {} (registry has {} items)", raw.networkId,
                    itemNames.size());
        }
        info.networkId = raw.networkId;
        info.count = raw.count;
        info.aux = static_cast<int>(raw.metadata);
        info.blockRuntimeId = raw.blockRuntimeId;
        if (raw.blockRuntimeId != 0 && it != itemNames.end()) {
            auto& pal = BlockPalette::Instance();
            const uint16_t local = pal.InternRuntime(static_cast<int32_t>(raw.blockRuntimeId));
            const int32_t hash = pal.Registry().Hash(local);
            if (local != 0 && pal.Registry().Name(local).empty() &&
                pal.Registry().LearnName(hash, it->second)) {
                Log("blocks", "learned {} for block id {} from an item stack", it->second, hash);
                game.BlockChanges().namesLearned = true;
            }
        }
        if (const auto* with = std::get_if<ItemExtraDataWithBlockingTick>(&raw.extra)) {
            info.canDestroy = with->canDestroy;
            info.canPlaceOn = with->canPlaceOn;
        } else if (const auto* without = std::get_if<ItemExtraDataWithoutBlockingTick>(&raw.extra)) {
            info.canDestroy = without->canDestroy;
            info.canPlaceOn = without->canPlaceOn;
        }
        if (const auto* nbt = bedrock::actions::NbtOf(raw)) {
            ItemNbtInfo parsed = ParseItemNbt(*nbt);
            if (parsed.ok) {
                info.nbtTags = parsed.tagCount;
                info.hasColor = parsed.hasColor;
                info.color = parsed.color;
                info.enchants = std::move(parsed.enchants);
                info.lore = std::move(parsed.lore);
                info.contents = std::move(parsed.contents);
                if (info.name == "minecraft:filled_map")
                    info.mapId = parsed.mapId;
                info.chargedItemCount = parsed.chargedItemCount;
                if (info.name == "minecraft:crossbow") {
                    const bool registered =
                        parsed.chargedItemCount > 0 && std::ranges::any_of(itemNames, [&](const auto& entry) {
                            return entry.first != 0 && entry.second == parsed.chargedItemName;
                        });
                    info.crossbow = parsed.Crossbow(registered);
                }
                info.chargedItemName = std::move(parsed.chargedItemName);
                info.customName = std::move(parsed.customName);
                info.damage = parsed.hasDamage ? std::max(0, parsed.damage) : 0;
            } else {
                // The byte searches cannot tell the item's own tags from those of a nested item.
                int damage = 0;
                FindNbtString(*nbt, "Name", info.customName);
                if (FindNbtInt(*nbt, "Damage", damage))
                    info.damage = std::max(0, damage);
            }
            info.enchanted =
                !info.enchants.empty() || Contains(*nbt, "ench") || Contains(*nbt, "Enchantments");
        }
        static const char* const kAlwaysGlint[] = {"minecraft:enchanted_golden_apple",
                                                   "minecraft:experience_bottle", "minecraft:nether_star",
                                                   "minecraft:end_crystal", "minecraft:enchanted_book"};
        for (const char* name : kAlwaysGlint)
            if (info.name == name)
                info.enchanted = true;
        return info;
    }

    bool bedrock::InventoryState::ItemOnCooldown(const ItemV4& item,
                                                 std::optional<itemcooldown::Type> action) const {
        if (item.networkId == 0 || item.count == 0)
            return false;
        const auto name = itemNames.find(item.networkId);
        if (name == itemNames.end())
            return false;
        const auto* cooldown = game.Cooldowns().find(name->second);
        return cooldown && (!action || cooldown->type == *action) &&
               game.Cooldowns().running.Active(cooldown->category);
    }

    void bedrock::InventoryState::ResetRevisions() {
        ++itemStateRevision;
        itemSlotRevisions.fill(0);
        itemCooldownRevisions.clear();
    }
}
