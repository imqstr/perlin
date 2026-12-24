#include "world/container/ContainerKind.hpp"
#include "world/inventory/Inventory.hpp"

#include <unordered_map>
#include "world/inventory/ItemNbt.hpp"

#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>
#include <iterator>
#include <map>
#include <tuple>
#include <limits>
#include <string>

namespace perlin::server {
    using Container = proto::ContainerSlotType;

    int MaxStack(int16_t networkId) {
        const CatalogItem* item = BlockCatalog::Instance().ItemById(networkId);
        if (!item)
            return 64;
        const std::string& n = item->name;
        const auto ends = [&](const char* suffix) {
            const std::string s = suffix;
            return n.size() >= s.size() && n.compare(n.size() - s.size(), s.size(), s) == 0;
        };
        const auto has = [&](const char* s) {
            return n.contains(s);
        };
        if (ends("_shulker_box") || n == "minecraft:shulker_box")
            return 1;
        if (item->maxStack > 0)
            return item->maxStack; // straw beds, unlike regular beds, stack to 16.
        if (ends("_bed") || n == "minecraft:bed")
            return 1;
        if (!item->block) {
            if (has("_sword") || has("_pickaxe") || has("_axe") || has("_shovel") || has("_hoe") ||
                has("_helmet") || has("_chestplate") || has("_leggings") || has("_boots") ||
                has("_horse_armor") || has("_boat") || has("_raft") || has("_minecart") || has("_bed") ||
                has("_bundle") || has("_harness") || has("potion") || has("_pottery_sherd") && false)
                return 1;
            for (const char* single : {"bow",
                                       "crossbow",
                                       "shield",
                                       "trident",
                                       "mace",
                                       "fishing_rod",
                                       "carrot_on_a_stick",
                                       "warped_fungus_on_a_stick",
                                       "flint_and_steel",
                                       "shears",
                                       "elytra",
                                       "saddle",
                                       "totem_of_undying",
                                       "brush",
                                       "spyglass",
                                       "compass",
                                       "recovery_compass",
                                       "clock",
                                       "map",
                                       "filled_map",
                                       "writable_book",
                                       "written_book",
                                       "enchanted_book",
                                       "bucket",
                                       "water_bucket",
                                       "lava_bucket",
                                       "milk_bucket",
                                       "powder_snow_bucket",
                                       "cod_bucket",
                                       "salmon_bucket",
                                       "pufferfish_bucket",
                                       "tropical_fish_bucket",
                                       "axolotl_bucket",
                                       "tadpole_bucket",
                                       "armor_stand",
                                       "lead",
                                       "name_tag",
                                       "goat_horn",
                                       "music_disc"})
                if (n == std::string("minecraft:") + single)
                    return 1;
            if (has("music_disc") || ends("_banner_pattern") || ends("_smithing_template"))
                return 1;
            if (has("ender_pearl") || has("snowball") || ends("_egg") && !has("spawn") || ends("_sign") ||
                ends("_banner") || n == "minecraft:honey_bottle" || n == "minecraft:bucket")
                return 16;
            return 64;
        }
        if (ends("_sign") || ends("_banner"))
            return 16;
        return 64;
    }

    ItemStack* PlayerInventory::Resolve(Container type, int slot) {
        switch (type) {
        case Container::HotbarAndInventory:
            return slot >= 0 && slot < kMainSlots ? &main[static_cast<size_t>(slot)] : nullptr;
        case Container::Hotbar:
            return slot >= 0 && slot < kHotbar ? &main[static_cast<size_t>(slot)] : nullptr;
        case Container::Inventory:
            return slot >= 0 && slot < kMainSlots - kHotbar ? &main[static_cast<size_t>(slot + kHotbar)]
                                                            : nullptr;
        case Container::Armor:
            return slot >= 0 && slot < 4 ? &armor[static_cast<size_t>(slot)] : nullptr;
        case Container::Offhand:
            return &offhand;
        case Container::Cursor:
            return &cursor;
        case Container::CreativeOutput:
            return &output;
        case Container::CraftingOutput:
            // Enchanting uses the common UI result in the stack-request protocol.
            return containerKind == -1 || containerKind == 5 || containerKind == 12 ? &output : nullptr;
        case Container::SmithingTableResult:
            return containerKind == 7 ? &output : nullptr;
        case Container::StonecutterResult:
            return containerKind == 6 ? &output : nullptr;
        case Container::AnvilResult:
            return containerKind == 11 ? &output : nullptr;
        case Container::GrindstoneResult:
            return containerKind == 8 ? &output : nullptr;
        case Container::LoomResult:
            return containerKind == 9 ? &output : nullptr;
        case Container::CartographyResult:
            return containerKind == 10 ? &output : nullptr;
        case Container::CraftingInput:
            return (containerKind == -1 && slot >= 28 && slot <= 31) ||
                           (containerKind == 5 && slot >= 32 && slot <= 40)
                       ? &craft[static_cast<size_t>(slot)]
                       : nullptr;
        case Container::StonecutterInput:
            return containerKind == 6 && slot >= 0 && slot < static_cast<int>(craft.size())
                       ? &craft[static_cast<size_t>(slot)]
                       : nullptr;
        case Container::SmithingTableInput:
            return containerKind == 7 && slot == 51 ? &craft[51] : nullptr;
        case Container::SmithingTableMaterial:
            return containerKind == 7 && slot == 52 ? &craft[52] : nullptr;
        case Container::SmithingTableTemplate:
            return containerKind == 7 && slot == 53 ? &craft[53] : nullptr;
        case Container::AnvilInput:
            return containerKind == 11 && slot == 1 ? &craft[1] : nullptr;
        case Container::AnvilMaterial:
            return containerKind == 11 && slot == 2 ? &craft[2] : nullptr;
        case Container::GrindstoneInput:
            return containerKind == 8 && slot == 16 ? &craft[16] : nullptr;
        case Container::GrindstoneAdditional:
            return containerKind == 8 && slot == 17 ? &craft[17] : nullptr;
        case Container::LoomInput:
            return containerKind == 9 && slot == 9 ? &craft[9] : nullptr;
        case Container::LoomDye:
            return containerKind == 9 && slot == 10 ? &craft[10] : nullptr;
        case Container::LoomMaterial:
            return containerKind == 9 && slot == 11 ? &craft[11] : nullptr;
        case Container::CartographyInput:
        case Container::CartographyAdditional:
            return containerKind == 10 && slot >= 0 && slot < static_cast<int>(craft.size())
                       ? &craft[static_cast<size_t>(slot)]
                       : nullptr;
        case Container::EnchantingInput:
            return containerKind == 12 && slot == 14 ? &craft[14] : nullptr;
        case Container::EnchantingLapis:
            return containerKind == 12 && slot == 15 ? &craft[15] : nullptr;
        case Container::BeaconPayment:
            return nullptr;
        case Container::Crafter:
            return containerKind == container::Crafter && slot >= 0 && slot < 9 && container.size() == 9 &&
                           !(crafterDisabled & (1u << slot))
                       ? &container[static_cast<size_t>(slot)]
                       : nullptr;
        case Container::Container:
        case Container::Barrel:
        case Container::Shulker:
            if (containerKind == container::Crafter)
                return nullptr;
            return container::GeneralStorage(containerKind) && slot >= 0 &&
                           slot < static_cast<int>(container.size())
                       ? &container[static_cast<size_t>(slot)]
                       : nullptr;
        case Container::BrewingInput:
            return containerKind == 13 && container.size() == 5 ? &container[0] : nullptr;
        case Container::BrewingResult:
            return containerKind == 13 && container.size() == 5 && slot >= 1 && slot <= 3
                       ? &container[static_cast<size_t>(slot)]
                       : nullptr;
        case Container::BrewingFuel:
            return containerKind == 13 && container.size() == 5 ? &container[4] : nullptr;
        case Container::FurnaceIngredient:
        case Container::BlastFurnaceIngredient:
        case Container::SmokerIngredient:
            return containerKind >= 2 && containerKind <= 4 && container.size() == 3 ? &container[0]
                                                                                     : nullptr;
        case Container::FurnaceFuel:
            return containerKind >= 2 && container.size() == 3 ? &container[1] : nullptr;
        case Container::FurnaceOutput:
            return containerKind >= 2 && container.size() == 3 ? &container[2] : nullptr;
        default:
            return nullptr;
        }
    }

    ItemStack PlayerInventory::MakeStack(int16_t networkId, int count) {
        ItemStack s;
        s.networkId = networkId;
        s.count = static_cast<uint16_t>(count);
        s.stackId = NewStackId();
        return s;
    }

    ItemStack PlayerInventory::MakeCreativeStack(uint32_t entryId) {
        const auto entry = BlockCatalog::Instance().CreativeEntry(entryId);
        if (!entry)
            return {};
        ItemStack stack = MakeStack(entry->networkId, MaxStack(entry->networkId));
        stack.meta = entry->meta;
        return stack;
    }

    int PlayerInventory::Give(int16_t networkId, int count) {
        if (networkId == 0 || count <= 0)
            return std::max(0, count);
        ItemStack stack;
        stack.networkId = networkId;
        int remaining = count;
        while (remaining > 0) {
            stack.count = static_cast<uint16_t>(std::min(remaining, 65535));
            const int left = Give(stack);
            remaining -= stack.count - left;
            if (left != 0)
                break;
        }
        return remaining;
    }

    int PlayerInventory::Give(const ItemStack& stack) {
        if (stack.Empty())
            return 0;
        int left = stack.count;
        const int limit = MaxStack(stack.networkId);
        for (ItemStack& s : main) {
            if (left <= 0)
                break;
            if (!s.Empty() && s.Same(stack) && s.count < limit) {
                const int add = std::min<int>(left, limit - s.count);
                s.count = static_cast<uint16_t>(s.count + add);
                if (s.stackId <= 0)
                    s.stackId = NewStackId();
                left -= add;
            }
        }
        for (ItemStack& s : main) {
            if (left <= 0)
                break;
            if (s.Empty()) {
                s = stack;
                const int add = std::min(left, limit);
                s.count = static_cast<uint16_t>(add);
                s.stackId = NewStackId();
                left -= add;
            }
        }
        return left;
    }

    bool PlayerInventory::TakeHeld(int count) {
        ItemStack& s = HeldRef();
        if (count <= 0 || s.Empty() || s.count < count)
            return false;
        s.count = static_cast<uint16_t>(s.count - count);
        if (s.count == 0)
            s = ItemStack{};
        // A count-only mutation does not replace the surviving stack. Keep its ID
        // so another in-flight action for the same stack is not rejected as stale.
        else if (s.stackId <= 0)
            s.stackId = NewStackId();
        return true;
    }

    bool PlayerInventory::ConsumeHeldTotem() {
        const auto* def = BlockCatalog::Instance().ItemByName("minecraft:totem_of_undying");
        if (!def)
            return false;
        for (ItemStack* hand : {&main[static_cast<size_t>(selected)], &offhand}) {
            if (hand->Empty() || hand->networkId != def->networkId)
                continue;
            if (--hand->count == 0)
                *hand = {};
            return true;
        }
        return false;
    }

    bool PlayerInventory::MatchesHeld(const proto::ItemV4& quoted) const {
        const ItemStack& held = Held();
        // Legacy/synthetic item-use packets may omit the snapshot entirely.
        if (quoted.networkId == 0 && quoted.count == 0 && !quoted.stackId)
            return true;
        return !held.Empty() && quoted.networkId == held.networkId && quoted.metadata == held.meta &&
               (!quoted.stackId || *quoted.stackId <= 0 || *quoted.stackId == held.stackId);
    }

    int ArmorSlotFor(int16_t networkId) {
        const CatalogItem* item = BlockCatalog::Instance().ItemById(networkId);
        if (!item)
            return -1;
        std::string n = item->name;
        if (n.starts_with("minecraft:"))
            n.erase(0, 10);
        const auto ends = [&](const char* s) {
            const size_t l = std::char_traits<char>::length(s);
            return n.size() >= l && n.compare(n.size() - l, l, s) == 0;
        };
        if (ends("_helmet") || n == "carved_pumpkin" || ends("_skull") || ends("_head") || n == "skull")
            return 0;
        if (ends("_chestplate") || n == "elytra")
            return 1;
        if (ends("_leggings"))
            return 2;
        if (ends("_boots"))
            return 3;
        return -1;
    }

    proto::ItemV4 ToWire(const ItemStack& stack) {
        proto::ItemV4 out;
        if (stack.Empty())
            return out;
        out.networkId = stack.networkId;
        out.count = stack.count;
        out.hasStackId = true;
        out.stackId = stack.stackId;
        if (const CatalogItem* item = BlockCatalog::Instance().ItemById(stack.networkId); item && item->block)
            out.blockRuntimeId =
                static_cast<uint32_t>(BlockCatalog::Instance().BlockHashForItem(*item, stack.meta));
        out.metadata = stack.meta;
        nbt::Value tag = ItemTag(stack);
        if (!tag.compound.empty()) {
            std::vector<uint8_t> nbt;
            nbt::Write(tag, nbt::Encoding::LittleEndian, nbt);
            const auto fill = [&](auto& extra) {
                extra.hasNbt = decltype(extra.hasNbt)::True;
                auto& tag = extra.nbt.emplace();
                tag.version = 1;
                tag.nbt.bytes = nbt;
            };
            if (out.networkId == net::context::ShieldItemID())
                fill(out.extra.emplace<1>());
            else
                fill(out.extra.emplace<2>());
        }
        return out;
    }

    std::string ItemNameOf(int16_t networkId) {
        const CatalogItem* item = BlockCatalog::Instance().ItemById(networkId);
        return item ? item->name : std::string();
    }

    int EnchantId(const std::string& name) {
        static const char* const kNames[] = {"protection",
                                             "fire_protection",
                                             "feather_falling",
                                             "blast_protection",
                                             "projectile_protection",
                                             "thorns",
                                             "respiration",
                                             "depth_strider",
                                             "aqua_affinity",
                                             "sharpness",
                                             "smite",
                                             "bane_of_arthropods",
                                             "knockback",
                                             "fire_aspect",
                                             "looting",
                                             "efficiency",
                                             "silk_touch",
                                             "unbreaking",
                                             "fortune",
                                             "power",
                                             "punch",
                                             "flame",
                                             "infinity",
                                             "luck_of_the_sea",
                                             "lure",
                                             "frost_walker",
                                             "mending",
                                             "binding",
                                             "vanishing",
                                             "impaling",
                                             "riptide",
                                             "loyalty",
                                             "channeling",
                                             "multishot",
                                             "piercing",
                                             "quick_charge",
                                             "soul_speed",
                                             "swift_sneak",
                                             "wind_burst",
                                             "density",
                                             "breach"};
        const std::string n = name.starts_with("minecraft:") ? name.substr(10) : name;
        for (int i = 0; i < static_cast<int>(std::size(kNames)); i++)
            if (n == kNames[i])
                return i;
        return -1;
    }

    int MaxDurability(int16_t networkId) {
        const CatalogItem* item = BlockCatalog::Instance().ItemById(networkId);
        if (!item || item->block)
            return 0;
        if (item->maxDurability >= 0)
            return item->maxDurability;
        std::string n = item->name;
        if (n.starts_with("minecraft:"))
            n.erase(0, 10);
        const auto ends = [&](const char* s) {
            return n.ends_with(s);
        };
        const auto tier = [&](int wood, int stone, int iron, int gold, int diamond, int netherite,
                              int copper) {
            if (n.starts_with("wooden_"))
                return wood;
            if (n.starts_with("stone_"))
                return stone;
            if (n.starts_with("iron_"))
                return iron;
            if (n.starts_with("golden_"))
                return gold;
            if (n.starts_with("diamond_"))
                return diamond;
            if (n.starts_with("netherite_"))
                return netherite;
            if (n.starts_with("copper_"))
                return copper;
            return 0;
        };
        if (ends("_sword") || ends("_pickaxe") || ends("_axe") || ends("_shovel") || ends("_hoe") ||
            ends("_spear"))
            return tier(59, 131, 250, 32, 1561, 2031, 190);
        const auto armor = [&](int base) {
            if (n.starts_with("leather_"))
                return 5 * base;
            if (n.starts_with("chainmail_"))
                return 15 * base;
            if (n.starts_with("iron_"))
                return 15 * base;
            if (n.starts_with("copper_"))
                return 11 * base;
            if (n.starts_with("golden_"))
                return 7 * base;
            if (n.starts_with("diamond_"))
                return 33 * base;
            if (n.starts_with("netherite_"))
                return 37 * base;
            return 0;
        };
        if (ends("_helmet"))
            return n == "turtle_helmet" ? 275 : armor(11);
        if (ends("_chestplate"))
            return armor(16);
        if (ends("_leggings"))
            return armor(15);
        if (ends("_boots"))
            return armor(13);
        static const std::unordered_map<std::string, int> kOther = {{"bow", 384},
                                                                    {"crossbow", 465},
                                                                    {"shield", 336},
                                                                    {"trident", 250},
                                                                    {"mace", 500},
                                                                    {"fishing_rod", 384},
                                                                    {"flint_and_steel", 64},
                                                                    {"shears", 238},
                                                                    {"elytra", 432},
                                                                    {"carrot_on_a_stick", 25},
                                                                    {"warped_fungus_on_a_stick", 100},
                                                                    {"brush", 64},
                                                                    {"wolf_armor", 64}};
        if (const auto it = kOther.find(n); it != kOther.end())
            return it->second;
        return 0;
    }

    int ArmorPoints(int16_t networkId) {
        const CatalogItem* item = BlockCatalog::Instance().ItemById(networkId);
        if (!item)
            return 0;
        std::string n = item->name;
        if (n.starts_with("minecraft:"))
            n.erase(0, 10);
        if (n == "turtle_helmet")
            return 2;
        int slot = -1;
        if (n.ends_with("_helmet"))
            slot = 0;
        else if (n.ends_with("_chestplate"))
            slot = 1;
        else if (n.ends_with("_leggings"))
            slot = 2;
        else if (n.ends_with("_boots"))
            slot = 3;
        if (slot < 0)
            return 0;
        static const std::pair<const char*, std::array<int, 4>> kTable[] = {
            {"leather_", {1, 3, 2, 1}},  {"chainmail_", {2, 5, 4, 1}}, {"iron_", {2, 6, 5, 2}},
            {"copper_", {2, 4, 3, 1}},   {"golden_", {2, 5, 3, 1}},    {"diamond_", {3, 8, 6, 3}},
            {"netherite_", {3, 8, 6, 3}}};
        for (const auto& [prefix, points] : kTable)
            if (n.starts_with(prefix))
                return points[static_cast<size_t>(slot)];
        return 0;
    }

    float ArmorToughness(int16_t networkId) {
        const CatalogItem* item = BlockCatalog::Instance().ItemById(networkId);
        if (!item || ArmorPoints(networkId) == 0)
            return 0;
        if (item->name.contains("netherite_"))
            return 3.0f;
        if (item->name.contains("diamond_"))
            return 2.0f;
        return 0;
    }

    float KnockbackResistance(int16_t networkId) {
        const CatalogItem* item = BlockCatalog::Instance().ItemById(networkId);
        return item && ArmorPoints(networkId) > 0 && item->name.contains("netherite_") ? 0.1f : 0.0f;
    }
}
