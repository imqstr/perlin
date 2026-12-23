#include "world/container/ContainerKind.hpp"
#include "world/actor/ActorManager.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/level/block/Waterlog.hpp"
#include "server/Server.hpp"
#include "common/Log.hpp"
#include "util/Json.hpp"
#include "world/inventory/ItemNbt.hpp"
#include "world/loot/BedrockLoot.hpp"

#include "world/crafting/Recipes.hpp"
#include "world/crafting/Crafter.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>
#include <map>
#include <tuple>

namespace perlin::server {
    namespace {
        std::string Bare(const std::string& n) {
            return n.starts_with("minecraft:") ? n.substr(10) : n;
        }

        // Full opaque blocks prevent the chest lid from opening. The old
        // actor collision heuristic also marks hoppers and glass solid.
        bool ChestLidBlocked(uint16_t block) {
            const auto& entry = bedrock::Blocks::Get().Entry(block);
            return entry.collisionCube && entry.solid && !entry.transparent;
        }

        proto::ContainerSlotType SlotType(int kind) {
            switch (kind) {
            case 1:
                return proto::ContainerSlotType::Barrel;
            case 2:
                return proto::ContainerSlotType::FurnaceIngredient;
            case 3:
                return proto::ContainerSlotType::BlastFurnaceIngredient;
            case 4:
                return proto::ContainerSlotType::SmokerIngredient;
            case 13:
                return proto::ContainerSlotType::BrewingInput;
            case container::Shulker:
                return proto::ContainerSlotType::Shulker;
            case container::Crafter:
                return proto::ContainerSlotType::Crafter;
            default:
                return proto::ContainerSlotType::Container;
            }
        }

        proto::WindowType WindowOf(int kind) {
            switch (kind) {
            case 2:
                return proto::WindowType::Furnace;
            case 3:
                return proto::WindowType::BlastFurnace;
            case 4:
                return proto::WindowType::Smoker;
            case 5:
                return proto::WindowType::Workbench;
            case 6:
                return proto::WindowType::Stonecutter;
            case 7:
                return proto::WindowType::SmithingTable;
            case 8:
                return proto::WindowType::Grindstone;
            case 9:
                return proto::WindowType::Loom;
            case 10:
                return proto::WindowType::Cartography;
            case 11:
                return proto::WindowType::Anvil;
            case 12:
                return proto::WindowType::Enchantment;
            case 13:
                return proto::WindowType::BrewingStand;
            case container::Crafter:
                return proto::WindowType::Crafter;
            case container::Hopper:
                return proto::WindowType::Hopper;
            case container::Dropper:
                return proto::WindowType::Dropper;
            case container::Dispenser:
                return proto::WindowType::Dispenser;
            default:
                return proto::WindowType::Container;
            }
        }

        std::string ItemName(int16_t id) {
            const CatalogItem* item = BlockCatalog::Instance().ItemById(id);
            return item ? item->name : std::string();
        }
    }

    int Server::ContainerKindOf(const std::string& blockName) {
        if (blockName.contains(':') && !blockName.starts_with("minecraft:")) {
            const auto* item = BlockCatalog::Instance().ItemByName(blockName);
            if (item && item->block && item->custom && item->custom->base == "minecraft:barrel")
                return 1;
        }
        const std::string n = Bare(blockName);
        if (n == "chest" || n == "trapped_chest")
            return 0;
        if (n == "barrel")
            return 1;
        if (container::ShulkerName(n))
            return container::Shulker;
        if (n == "ender_chest")
            return container::EnderChest;
        if (n == "furnace" || n == "lit_furnace")
            return 2;
        if (n == "blast_furnace" || n == "lit_blast_furnace")
            return 3;
        if (n == "smoker" || n == "lit_smoker")
            return 4;
        if (n == "crafting_table")
            return 5;
        // The stations whose slots are the player's own ui slots (nothing kept in the block).
        if (n == "stonecutter_block" || n == "stonecutter")
            return 6;
        if (n == "smithing_table")
            return 7;
        if (n == "grindstone")
            return 8;
        if (n == "loom")
            return 9;
        if (n == "cartography_table")
            return 10;
        if (n == "anvil" || n == "chipped_anvil" || n == "damaged_anvil")
            return 11;
        if (n == "enchanting_table")
            return 12;
        if (n == "brewing_stand")
            return 13;
        if (n == "campfire" || n == "soul_campfire")
            return 14;
        if (n == "crafter")
            return container::Crafter;
        if (n == "hopper")
            return container::Hopper;
        if (n == "dropper")
            return container::Dropper;
        if (n == "dispenser")
            return container::Dispenser;
        return -1;
    }

    int32_t Server::NextAutomationStackId() {
        if (automationStackId == INT32_MAX)
            automationStackId = 0x40000000;
        return automationStackId++;
    }

    Server::BlockContainer* Server::ContainerAt(int dim, int x, int y, int z) {
        const auto* world = LoadedWorld(dim);
        const auto range = RangeOf(dim);
        if (!world || y < range.minY || y > range.MaxY() || !world->Column(x >> 4, z >> 4))
            return nullptr;
        const int kind = ContainerKindOf(BlockRegistry::Instance().Name(world->GetBlock(x, y, z)));
        if (!container::Persistent(kind))
            return nullptr;
        auto [it, fresh] = containers.try_emplace(container::BlockKey(x, y, z, dim));
        auto& c = it->second;
        if (fresh) {
            c.kind = kind;
            c.dimension = dim;
            c.x = x;
            c.y = y;
            c.z = z;
            c.slots.resize(container::Slots(kind));
            blockEntityChunks.insert({dim, x >> 4, z >> 4});
        }
        return c.kind == kind ? &c : nullptr;
    }

    const Server::BlockContainer* Server::ChestPartner(const BlockContainer& c) const {
        if (c.kind != 0 || !c.paired)
            return nullptr;
        const auto it = containers.find(container::BlockKey(c.pairX, c.y, c.pairZ, c.dimension));
        if (it == containers.end())
            return nullptr;
        const auto& other = it->second;
        if (other.kind != 0 || !other.paired || other.pairX != c.x || other.pairZ != c.z ||
            other.pairLead == c.pairLead)
            return nullptr;
        const auto* world = LoadedWorld(c.dimension);
        if (!world || !world->Column(other.x >> 4, other.z >> 4) || !world->Column(c.x >> 4, c.z >> 4))
            return nullptr;
        return &other;
    }

    int64_t Server::ContainerViewKey(const BlockContainer& c) const {
        if (c.kind == 0 && c.paired && !c.pairLead)
            return container::BlockKey(c.pairX, c.y, c.pairZ, c.dimension);
        return container::BlockKey(c.x, c.y, c.z, c.dimension);
    }

    std::vector<ItemStack> Server::ContainerView(const BlockContainer& c) const {
        const auto* other = ChestPartner(c);
        if (!other)
            return c.slots;
        const auto& first = c.pairLead ? c : *other;
        const auto& second = c.pairLead ? *other : c;
        auto slots = first.slots;
        slots.insert(slots.end(), second.slots.begin(), second.slots.end());
        return slots;
    }

    void Server::PairChestAt(int dimension, int x, int y, int z) {
        auto* c = ContainerAt(dimension, x, y, z);
        if (!c || c->kind != 0 || c->paired)
            return;
        const auto* world = LoadedWorld(dimension);
        const uint16_t block = world->GetBlock(x, y, z);
        std::string facing;
        for (const auto& [k, v] : BlockRegistry::Instance().States(block))
            if (k == "minecraft:cardinal_direction")
                if (const auto* text = std::get_if<std::string>(&v))
                    facing = *text;
        int dx = 0, dz = 0;
        if (facing == "north")
            dx = -1;
        else if (facing == "south")
            dx = 1;
        else if (facing == "east")
            dz = -1;
        else if (facing == "west")
            dz = 1;
        else
            return;
        for (int side : {1, -1}) {
            const int ox = x + dx * side, oz = z + dz * side;
            if (!world->Column(ox >> 4, oz >> 4) || world->GetBlock(ox, y, oz) != block)
                continue;
            auto* other = ContainerAt(dimension, ox, y, oz);
            if (!other || other->kind != 0 || other->paired)
                continue;
            const int64_t a = container::BlockKey(x, y, z, dimension),
                          b = container::BlockKey(ox, y, oz, dimension);
            for (auto* player : InGamePlayers())
                if (player->openContainer == a || player->openContainer == b) {
                    player->CloseWindowFromServer();
                    CloseContainer(*player);
                }
            c->paired = other->paired = true;
            c->pairLead = side == -1;
            other->pairLead = !c->pairLead;
            c->pairX = other->x;
            c->pairZ = other->z;
            other->pairX = c->x;
            other->pairZ = c->z;
            // Make sure a pair spanning chunks is saved and both visual actors are refreshed.
            blockEntityChunks.insert({dimension, x >> 4, z >> 4});
            blockEntityChunks.insert({dimension, ox >> 4, oz >> 4});
            QueueBlockUpdate(dimension, x, y, z, block, 0);
            QueueBlockUpdate(dimension, ox, y, oz, block, 0);
            redstone.Notify({dimension, x, y, z});
            redstone.Notify({dimension, ox, y, oz});
            break;
        }
    }

    std::optional<int> Server::RedstoneAnalog(Redstone::Pos p) const {
        const ChunkManager* world = LoadedWorld(p.dimension);
        if (!world || !world->Column(p.x >> 4, p.z >> 4))
            return std::nullopt;
        const auto block = world->GetBlock(p.x, p.y, p.z);
        const std::string name = BlockRegistry::Instance().Name(block);
        const int kind = ContainerKindOf(name);
        if (kind == container::Crafter) {
            const auto it = containers.find(container::BlockKey(p.x, p.y, p.z, p.dimension));
            if (it == containers.end())
                return 0;
            int output = 0;
            for (size_t i = 0; i < it->second.slots.size(); ++i)
                if (!it->second.slots[i].Empty() || (it->second.crafterDisabled & (1u << i)))
                    ++output;
            return output;
        }
        if ((container::GeneralStorage(kind) && kind != container::EnderChest) || kind == 2 || kind == 3 ||
            kind == 4 || kind == 13) {
            const auto it = containers.find(container::BlockKey(p.x, p.y, p.z, p.dimension));
            if (it == containers.end() || it->second.slots.empty())
                return 0;
            double filled = 0;
            size_t slotCount = 0;
            const auto add = [&](const BlockContainer& c) {
                slotCount += c.slots.size();
                for (const auto& stack : c.slots)
                    if (!stack.Empty())
                        filled += std::clamp(static_cast<double>(stack.count) /
                                                 std::max(1, MaxStack(stack.networkId)),
                                             0.0, 1.0);
            };
            add(it->second);
            if (const auto* other = ChestPartner(it->second))
                add(*other);
            return filled > 0 ? 1 + static_cast<int>(std::floor(14 * filled / slotCount)) : 0;
        }
        const auto states = BlockRegistry::Instance().States(block);
        if (name.ends_with("copper_bulb")) {
            for (const auto& [key, value] : states)
                if (key == "lit")
                    if (const auto* b = std::get_if<bool>(&value))
                        return *b ? 15 : 0;
        } else if (name == "minecraft:composter" || name == "minecraft:cake" ||
                   name == "minecraft:cauldron") {
            for (const auto& [key, value] : states)
                if (const auto* n = std::get_if<int32_t>(&value)) {
                    if (name == "minecraft:composter" && key == "composter_fill_level")
                        return std::clamp<int>(*n, 0, 8);
                    if (name == "minecraft:cake" && key == "bite_counter")
                        return std::clamp(14 - 2 * (*n), 0, 14);
                    if (name == "minecraft:cauldron" && key == "fill_level")
                        return std::clamp((*n + 1) / 2, 0, 3);
                }
        }
        return std::nullopt;
    }

    // Wooden doors, trapdoors and fence gates open and close by hand (iron ones only by redstone). A door
    // stores the open state in its lower half; a gate opened from behind swings away from the player.
    bool Server::ToggleOpenable(Session& by, int dim, int x, int y, int z) {
        ChunkManager& world = World(dim);
        uint16_t block = world.GetBlock(x, y, z);
        const std::string name = BlockRegistry::Instance().Name(block);
        const bool door = name.ends_with("_door") && !name.ends_with("trapdoor");
        const bool trapdoor = name.ends_with("trapdoor");
        const bool gate = name.ends_with("fence_gate");
        if (!door && !trapdoor && !gate)
            return false;
        if (name == "minecraft:iron_door" || name == "minecraft:iron_trapdoor")
            return false;
        const auto upperHalf = [](uint16_t id) {
            for (const auto& [k, v] : BlockRegistry::Instance().States(id))
                if (k == "upper_block_bit")
                    if (const auto* b = std::get_if<bool>(&v))
                        return *b;
            return false;
        };
        if (door) {
            if (upperHalf(block)) {
                --y;
                block = world.GetBlock(x, y, z);
            }
            const auto upper = world.GetBlock(x, y + 1, z);
            if (BlockRegistry::Instance().Name(block) != name || upperHalf(block) ||
                BlockRegistry::Instance().Name(upper) != name || !upperHalf(upper))
                return false;
        }
        StateList states = BlockRegistry::Instance().States(block);
        bool open = false;
        for (const auto& [k, v] : states)
            if (k == "open_bit")
                if (const bool* b = std::get_if<bool>(&v))
                    open = !*b;
        const auto withOpen = [&](uint16_t id, bool value, const std::string* facing) {
            StateList st = BlockRegistry::Instance().States(id);
            for (auto& [k, v] : st) {
                if (k == "open_bit")
                    v = value;
                if (facing && k == "minecraft:cardinal_direction")
                    v = *facing;
            }
            const uint16_t next = BlockRegistry::Instance().Intern(BlockRegistry::Instance().Name(id), st);
            return BlockCatalog::Instance().KnownHash(BlockRegistry::Instance().Hash(next)) ? next : id;
        };
        std::string facing;
        if (gate && open) {
            // Swing away from the player: a gate seen from its back turns round first.
            const float yaw = by.Yaw();
            const int look =
                static_cast<int>(std::floor(yaw / 90.0f + 0.5f)) & 3; // 0 south, 1 west, 2 north, 3 east
            static const char* const kLook[4] = {"south", "west", "north", "east"};
            static const char* const kOpposite[4] = {"north", "east", "south", "west"};
            for (const auto& [k, v] : states)
                if (k == "minecraft:cardinal_direction")
                    if (const std::string* f = std::get_if<std::string>(&v); f && *f == kOpposite[look])
                        facing = kLook[look];
        }
        ApplyBlock(dim, x, y, z, withOpen(block, open, facing.empty() ? nullptr : &facing));
        const char* sound = door       ? (open ? "DoorOpen" : "DoorClose")
                            : trapdoor ? (open ? "TrapdoorOpen" : "TrapdoorClose")
                                       : (open ? "FenceGateOpen" : "FenceGateClose");
        const int32_t hash = BlockRegistry::Instance().Hash(block);
        for (Session* s : PlayersIn(dim))
            s->PlaySound(sound, x + 0.5, y + 0.5, z + 0.5, hash);
        return true;
    }

    bool Server::UseBlock(Session& by, int x, int y, int z) {
        const int dim = by.DimensionId();
        ChunkManager& world = World(dim);
        if (by.Spectator() || by.Visitor() || !by.InReach(x, y, z) || !world.Peek({x >> 4, z >> 4}))
            return false;
        const std::string name = BlockRegistry::Instance().Name(world.GetBlock(x, y, z));
        if (name == "minecraft:campfire" || name == "minecraft:soul_campfire") {
            // Food goes on a campfire's four spots and cooks in thirty seconds.
            ItemStack& held = by.Inventory().HeldRef();
            if (held.Empty() || !Recipes::Instance().Smelt(ItemName(held.networkId), 3, held.meta))
                return false;
            auto [it, fresh] = containers.try_emplace(container::BlockKey(x, y, z, dim));
            BlockContainer& c = it->second;
            if (fresh) {
                c.kind = 14;
                c.dimension = dim;
                c.x = x;
                c.y = y;
                c.z = z;
                c.slots.assign(4, ItemStack{});
            }
            for (size_t i = 0; i < 4; i++)
                if (c.slots[i].Empty()) {
                    c.slots[i] = held;
                    c.slots[i].count = 1;
                    c.timers[i] = 0;
                    if (!by.Creative()) {
                        by.Inventory().TakeHeld(1);
                        by.SendHeldSlot();
                    }
                    return true;
                }
            return false;
        }
        if (name == "minecraft:bed" || name.ends_with("_bed")) {
            by.StartSleeping(x, y, z);
            return true;
        }
        if (UseRedstone(dim, x, y, z))
            return true;
        if (ToggleOpenable(by, dim, x, y, z))
            return true;
        const int kind = ContainerKindOf(name);
        if (kind < 0)
            return false;
        if (HookContainerOpen(by, x, y, z, name))
            return true;
        CloseContainer(by);
        static int windowCounter = 0;
        const int window = 1 + (windowCounter++ % 99);
        if (kind == container::EnderChest) {
            if (ChestLidBlocked(world.GetBlock(x, y + 1, z)))
                return false;
            auto& inv = by.Inventory();
            inv.containerKind = kind;
            inv.container.assign(inv.enderChest.begin(), inv.enderChest.end());
            for (auto& item : inv.container)
                if (!item.Empty() && item.stackId == 0)
                    item.stackId = by.Inventory().NewStackId();
            by.openContainer = container::BlockKey(x, y, z, dim);
            by.OpenWindow(window, WindowOf(kind), x, y, z);
            ContainerLid(dim, x, y, z, kind, true);
            by.SendWindowContents(SlotType(kind), inv.container);
            return true;
        }
        if (!container::Persistent(kind)) {
            by.Inventory().containerKind = kind;
            by.Inventory().container.clear();
            if (kind == 12) {
                // Bookshelves around the table with air between them and it (the game's rule).
                int shelves = 0;
                const uint16_t shelf = BlockCatalog::Instance().DefaultBlock("minecraft:bookshelf");
                for (int dx = -2; dx <= 2; dx++)
                    for (int dz = -2; dz <= 2; dz++)
                        if (std::abs(dx) == 2 || std::abs(dz) == 2)
                            for (int dy = 0; dy <= 1; dy++)
                                if (world.GetBlock(x + dx, y + dy, z + dz) == shelf &&
                                    world.GetBlock(x + dx / 2, y + dy, z + dz / 2) == BlockRegistry::kAir)
                                    shelves++;
                by.Inventory().bookshelves = shelves;
                by.Inventory().enchantOffers.clear();
            }
            by.OpenWindow(window, WindowOf(kind), x, y, z);
            return true;
        }
        auto* found = ContainerAt(dim, x, y, z);
        if (!found)
            return false;
        BlockContainer& c = *found;
        BlockContainer* other = ChestPartner(c);
        if (kind == 0) {
            if (c.paired && !other)
                return false; // don't expose an incomplete pair at a chunk boundary
            if (ChestLidBlocked(world.GetBlock(x, y + 1, z)) ||
                (other && ChestLidBlocked(world.GetBlock(other->x, y + 1, other->z))))
                return false;
            if (other) {
                SendContainerActor(by, c.x, c.y, c.z);
                SendContainerActor(by, other->x, other->y, other->z);
            }
        }
        if (kind == container::Shulker) {
            static constexpr int directions[6][3] = {{0, -1, 0}, {0, 1, 0},  {0, 0, -1},
                                                     {0, 0, 1},  {-1, 0, 0}, {1, 0, 0}};
            const auto& d = directions[std::clamp(c.facing, 0, 5)];
            if (BlockSolid(world.GetBlock(x + d[0], y + d[1], z + d[2])))
                return false;
            SendContainerActor(by, x, y, z);
        }
        by.Inventory().containerKind = kind;
        by.Inventory().crafterDisabled = kind == container::Crafter ? c.crafterDisabled : 0;
        if (kind == container::Crafter)
            SendContainerActor(by, x, y, z);
        const auto assignIds = [&](BlockContainer& half) {
            for (ItemStack& slot : half.slots)
                if (!slot.Empty() && slot.stackId == 0)
                    slot.stackId = NextAutomationStackId();
        };
        assignIds(c);
        if (other)
            assignIds(*other);
        by.Inventory().container = ContainerView(c);
        by.openContainer = ContainerViewKey(c);
        by.OpenWindow(window, WindowOf(kind), x, y, z);
        const auto& lead = other && !c.pairLead ? *other : c;
        ContainerLid(dim, lead.x, lead.y, lead.z, kind, true);
        by.SendWindowContents(SlotType(kind), by.Inventory().container);
        if ((kind >= 2 && kind <= 4) || kind == 13) {
            by.SendWindowData(0, c.cook);
            by.SendWindowData(1, c.burn);
            by.SendWindowData(2, c.burnMax);
        }
        return true;
    }

    void Server::ToggleCrafterSlot(Session& by, int x, int y, int z, int slot, bool disabled) {
        if (slot < 0 || slot >= 9 || by.Spectator() || by.Visitor() ||
            by.Inventory().containerKind != container::Crafter || !by.InReach(x, y, z) ||
            by.openContainer != container::BlockKey(x, y, z, by.DimensionId()))
            return;
        auto* c = ContainerAt(by.DimensionId(), x, y, z);
        if (!c || c->kind != container::Crafter || c->slots.size() != 9)
            return;
        if (!disabled || c->slots[slot].Empty()) {
            const auto bit = static_cast<uint16_t>(1u << slot);
            c->crafterDisabled = disabled ? static_cast<uint16_t>(c->crafterDisabled | bit)
                                          : static_cast<uint16_t>(c->crafterDisabled & ~bit);
            redstone.Notify({c->dimension, x, y, z});
        }
        for (auto* player : PlayersIn(c->dimension))
            if (player->HasSent({x >> 4, z >> 4}) || player->openContainer == by.openContainer)
                SendContainerActor(*player, x, y, z);
        PushContainer(*c, true);
    }

    void Server::SyncContainer(Session& by) {
        auto& inv = by.Inventory();
        if (inv.containerKind == container::EnderChest) {
            if (inv.container.size() == inv.enderChest.size())
                std::copy(inv.container.begin(), inv.container.end(), inv.enderChest.begin());
            return;
        }
        const auto it = containers.find(by.openContainer);
        if (it == containers.end())
            return;
        auto& c = it->second;
        const auto& next = by.Inventory().container;
        if (c.kind >= 2 && c.kind <= 4 && c.slots.size() == 3 && next.size() == 3 &&
            !c.slots[0].Same(next[0]))
            c.cook = 0;
        if (c.kind == 13 && c.slots.size() == 5 && next.size() == 5 && !c.slots[0].Same(next[0]))
            c.cook = 0;
        auto* other = ChestPartner(c);
        if (other && c.pairLead) {
            if (next.size() != c.slots.size() + other->slots.size())
                return;
            std::copy_n(next.begin(), c.slots.size(), c.slots.begin());
            std::copy(next.begin() + static_cast<std::ptrdiff_t>(c.slots.size()), next.end(),
                      other->slots.begin());
            redstone.Notify({other->dimension, other->x, other->y, other->z});
        } else {
            if (c.paired || next.size() != c.slots.size())
                return;
            c.slots = next;
        }
        redstone.Notify({c.dimension, c.x, c.y, c.z});
        for (Session* s : InGamePlayers())
            if (s != &by && s->openContainer == by.openContainer) {
                s->Inventory().container = next;
                s->SendWindowContents(SlotType(c.kind), next);
            }
    }

    void Server::CloseContainer(Session& by) {
        PlayerInventory& inv = by.Inventory();
        bool gave = false;
        const auto returnSlot = [&](ItemStack& s) {
            if (s.Empty())
                return;
            const ItemStack original = s;
            s = {};
            const int left = inv.Give(original);
            if (left > 0) {
                ItemStack rest = original;
                rest.count = static_cast<uint16_t>(left);
                DropFromPlayer(by, rest);
            }
            gave = true;
        };
        for (ItemStack& s : inv.craft)
            returnSlot(s);
        returnSlot(inv.cursor);
        inv.output = {};
        const int64_t was = by.openContainer;
        const int wasKind = inv.containerKind;
        if (inv.containerKind >= 0) {
            SyncContainer(by);
            inv.containerKind = -1;
            inv.crafterDisabled = 0;
            inv.container.clear();
        }
        by.openContainer = INT64_MIN;
        if (wasKind == container::EnderChest && was != INT64_MIN) {
            const auto coord = [](uint64_t n) {
                int v = static_cast<int>(n & 0x3ffffff);
                return v >= 0x2000000 ? v - 0x4000000 : v;
            };
            const uint64_t key = static_cast<uint64_t>(was);
            ContainerLid(static_cast<int>((key >> 10) & 3), coord(key >> 38),
                         static_cast<int>(key & 1023) - 512, coord(key >> 12), wasKind, false);
        } else if (const auto it = containers.find(was); it != containers.end())
            ContainerLid(it->second.dimension, it->second.x, it->second.y, it->second.z, it->second.kind,
                         false);
        by.ClearWindow();
        if (gave)
            by.SendInventory();
    }

    // A chest's lid opens for its first viewer and shuts after its last (the block event carries
    // how many are looking); a barrel shows it through its open_bit. Both with the game's sounds.
    void Server::ContainerLid(int dimension, int x, int y, int z, int kind, bool opening) {
        if (kind != 0 && kind != 1 && kind != container::Shulker && kind != container::EnderChest)
            return;
        const int64_t key = container::BlockKey(x, y, z, dimension);
        int viewers = 0;
        for (Session* s : InGamePlayers())
            if (s->openContainer == key)
                viewers++;
        // Every change in viewer count changes trapped-chest weak power, including
        // intermediate opens and closes of a double chest. Comparator fullness is separate.
        if (kind == 0 &&
            BlockRegistry::Instance().Name(BlockAt(dimension, x, y, z)) == "minecraft:trapped_chest") {
            redstone.Notify({dimension, x, y, z});
            const auto it = containers.find(key);
            if (it != containers.end())
                if (const auto* other = ChestPartner(it->second))
                    redstone.Notify({dimension, other->x, other->y, other->z});
        }
        if (opening ? viewers != 1 : viewers != 0)
            return; // only the first opening and the last closing move the lid
        const std::vector<Session*> near = PlayersIn(dimension);
        if (kind == 0 || kind == container::Shulker || kind == container::EnderChest) {
            const auto it = containers.find(key);
            const auto* other = it != containers.end() ? ChestPartner(it->second) : nullptr;
            for (Session* s : near) {
                s->SendBlockEvent(x, y, z, 1, viewers);
                if (other)
                    s->SendBlockEvent(other->x, other->y, other->z, 1, viewers);
                const char* sound =
                    kind == container::Shulker      ? (opening ? "ShulkerBoxOpen" : "ShulkerBoxClosed")
                    : kind == container::EnderChest ? (opening ? "EnderChestOpen" : "EnderChestClosed")
                                                    : (opening ? "ChestOpen" : "ChestClosed");
                s->PlaySound(sound, x + 0.5, y + 0.5, z + 0.5);
            }
            return;
        }
        const uint16_t current = BlockAt(dimension, x, y, z);
        auto states = BlockRegistry::Instance().States(current);
        bool changed = false;
        for (auto& st : states)
            if (st.first == "open_bit") {
                if (std::holds_alternative<bool>(st.second))
                    st.second = opening;
                else
                    st.second = static_cast<int32_t>(opening ? 1 : 0);
                changed = true;
            }
        if (changed)
            ApplyBlock(dimension, x, y, z,
                       BlockRegistry::Instance().Intern(BlockRegistry::Instance().Name(current), states));
        for (Session* s : near)
            s->PlaySound(opening ? "BarrelOpen" : "BarrelClose", x + 0.5, y + 0.5, z + 0.5);
    }

    void Server::DropContainer(int dimension, int x, int y, int z) {
        const auto key = container::BlockKey(x, y, z, dimension);
        const auto it = containers.find(key);
        const auto viewKey = it != containers.end() ? ContainerViewKey(it->second) : key;
        for (Session* s : InGamePlayers())
            if (s->openContainer == viewKey || s->openContainer == key) {
                if (s->Inventory().containerKind == container::EnderChest)
                    SyncContainer(*s);
                s->Inventory().containerKind = -1;
                s->Inventory().crafterDisabled = 0;
                s->Inventory().container.clear();
                s->openContainer = INT64_MIN;
                s->CloseWindowFromServer();
            }
        if (it == containers.end())
            return;
        if (it->second.kind == 0 && it->second.paired) {
            // A half may be unloaded but its saved actor is still tracked in memory.
            const auto partner =
                containers.find(container::BlockKey(it->second.pairX, y, it->second.pairZ, dimension));
            if (partner != containers.end() && partner->second.paired && partner->second.pairX == x &&
                partner->second.pairZ == z) {
                auto& other = partner->second;
                other.paired = false;
                other.pairLead = false;
                blockEntityChunks.insert({dimension, other.x >> 4, other.z >> 4});
                if (const auto* world = LoadedWorld(dimension);
                    world && world->Column(other.x >> 4, other.z >> 4))
                    QueueBlockUpdate(dimension, other.x, other.y, other.z,
                                     world->GetBlock(other.x, other.y, other.z), 0);
                redstone.Notify({dimension, other.x, other.y, other.z});
            }
        }
        // Shulker contents travel in the dropped box, never as separate entities.
        if (it->second.kind != container::Shulker)
            for (const ItemStack& stack : it->second.slots)
                if (!stack.Empty())
                    SpawnItem(stack, x + 0.5, y + 0.5, z + 0.5, 0.0, 0.15, 0.0, 10, dimension);
        blockEntityChunks.insert({dimension, x >> 4, z >> 4});
        containers.erase(it);
    }

    void Server::PlaceShulker(int dimension, int x, int y, int z, const ItemStack& item, int face) {
        auto* c = ContainerAt(dimension, x, y, z);
        if (!c || c->kind != container::Shulker)
            return;
        c->facing = std::clamp(face, 0, 5);
        c->boxItem = item;
        c->boxItem.count = 1;
        c->boxItem.stackId = 0;
        nbt::Value extra;
        if (nbt::Read(item.extraNbt, nbt::Encoding::LittleEndian, extra) && extra.type == nbt::Compound) {
            ItemListFromNbt(extra.Find("Items"), nullptr, c->slots);
            std::erase_if(extra.compound, [](const nbt::Value::Entry& entry) {
                return entry.first == "Items";
            });
            c->boxItem.extraNbt.clear();
            if (!extra.compound.empty())
                nbt::Write(extra, nbt::Encoding::LittleEndian, c->boxItem.extraNbt);
        }
        redstone.Notify({dimension, x, y, z});
    }

    bool Server::DropShulker(int dimension, int x, int y, int z, uint16_t block, bool onlyFilled) {
        const auto* def = BlockCatalog::Instance().ItemByName(BlockRegistry::Instance().Name(block));
        if (!def)
            return false;
        const auto* c = ContainerAt(dimension, x, y, z);
        const bool filled = c && std::ranges::any_of(c->slots, [](const ItemStack& item) {
                                return !item.Empty();
                            });
        if (onlyFilled && !filled)
            return false;
        ItemStack drop = c ? c->boxItem : ItemStack{};
        drop.networkId = def->networkId;
        drop.count = 1;
        drop.stackId = 0;
        nbt::Value extra = nbt::Value::Make(nbt::Compound);
        if (!drop.extraNbt.empty()) {
            nbt::Value saved;
            if (nbt::Read(drop.extraNbt, nbt::Encoding::LittleEndian, saved) && saved.type == nbt::Compound)
                extra = std::move(saved);
        }
        std::erase_if(extra.compound, [](const nbt::Value::Entry& entry) {
            return entry.first == "Items";
        });
        if (filled)
            extra.Set("Items", ItemListToNbt(c->slots));
        drop.extraNbt.clear();
        if (!extra.compound.empty())
            nbt::Write(extra, nbt::Encoding::LittleEndian, drop.extraNbt);
        SpawnItem(drop, x + 0.5, y + 0.5, z + 0.5, 0, 0.15, 0, 10, dimension);
        return true;
    }

    void Server::SendContainerActor(Session& by, int x, int y, int z) {
        const auto it = containers.find(container::BlockKey(x, y, z, by.DimensionId()));
        if (it == containers.end() || (it->second.kind != container::Shulker && it->second.kind != 0 &&
                                       it->second.kind != container::Crafter))
            return;
        const auto* c = &it->second;
        nbt::Writer w(nbt::Encoding::Network);
        w.BeginRoot();
        w.PutString("id", c->kind == 0 ? "Chest" : c->kind == container::Crafter ? "Crafter" : "ShulkerBox");
        w.PutInt("x", x);
        w.PutInt("y", y);
        w.PutInt("z", z);
        w.PutByte("isMovable", 1);
        w.PutByte("Findable", 0);
        if (c->kind == container::Shulker) {
            w.PutByte("facing", static_cast<int8_t>(c->facing));
            if (!c->boxItem.name.empty())
                w.PutString("CustomName", c->boxItem.name);
        } else if (c->kind == container::Crafter) {
            w.PutShort("disabled_slots", static_cast<int16_t>(c->crafterDisabled));
        } else if (c->paired) {
            w.PutByte("pairlead", c->pairLead ? 1 : 0);
            w.PutInt("pairx", c->pairX);
            w.PutInt("pairz", c->pairZ);
        }
        w.EndCompound();
        proto::BlockEntityDataPacket pkt;
        pkt.position = {x, y, z};
        pkt.nbt.bytes = std::move(w.Bytes());
        by.Send(pkt);
    }

    void Server::SendContainerActors(Session& by, ChunkPos pos) {
        if (!blockEntityChunks.contains({by.DimensionId(), pos.x, pos.z}))
            return;
        // Don't disclose private inventory data in chunk packets; only visual actor fields.
        for (const auto& [key, c] : containers)
            if ((c.kind == container::Shulker || c.kind == container::Crafter || (c.kind == 0 && c.paired)) &&
                c.dimension == by.DimensionId() && (c.x >> 4) == pos.x && (c.z >> 4) == pos.z)
                SendContainerActor(by, c.x, c.y, c.z);
    }

    void Server::PushContainer(BlockContainer& c, bool slotsChanged) {
        const int64_t key = ContainerViewKey(c);
        if (slotsChanged) {
            redstone.Notify({c.dimension, c.x, c.y, c.z});
            if (auto* other = ChestPartner(c))
                redstone.Notify({other->dimension, other->x, other->y, other->z});
        }
        for (Session* s : InGamePlayers())
            if (s->openContainer == key) {
                if (slotsChanged) {
                    auto view = ContainerView(c);
                    if (view.size() != s->Inventory().container.size())
                        continue;
                    s->Inventory().container = std::move(view);
                    if (c.kind == container::Crafter)
                        s->Inventory().crafterDisabled = c.crafterDisabled;
                    s->SendWindowContents(SlotType(c.kind), s->Inventory().container);
                }
                if ((c.kind >= 2 && c.kind <= 4) || c.kind == 13) {
                    s->SendWindowData(0, c.cook);
                    s->SendWindowData(1, c.burn);
                    s->SendWindowData(2, c.burnMax);
                }
            }
    }

    namespace {
        constexpr int kFaces[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};
        int NumberState(uint16_t block, std::string_view key, int fallback = 0) {
            for (const auto& [name, value] : BlockRegistry::Instance().States(block))
                if (name == key) {
                    if (const auto* n = std::get_if<int32_t>(&value))
                        return *n;
                    if (const auto* b = std::get_if<bool>(&value))
                        return *b;
                }
            return fallback;
        }
        int CrafterFace(uint16_t block) {
            static constexpr std::string_view names[] = {"down", "up", "north", "south", "west", "east"};
            for (const auto& [key, value] : BlockRegistry::Instance().States(block))
                if (key == "orientation")
                    if (const auto* text = std::get_if<std::string>(&value))
                        for (int i = 0; i < 6; ++i)
                            if (text->starts_with(std::string(names[i]) + "_"))
                                return i;
            return -1;
        }
        uint16_t BooleanState(uint16_t block, std::string_view key, bool state) {
            auto& reg = BlockRegistry::Instance();
            auto states = reg.States(block);
            for (auto& [name, value] : states)
                if (name == key) {
                    if (std::holds_alternative<bool>(value))
                        value = state;
                    else
                        value = static_cast<int32_t>(state);
                    const auto hash = BlockNetworkHash(reg.Name(block), states);
                    auto& catalog = BlockCatalog::Instance();
                    return catalog.KnownHash(hash) ? catalog.RegistryId(hash) : block;
                }
            return block;
        }
        // Accessible slots on the face an item enters through. Face 1 is the top.
        std::vector<int> InputSlots(const Server::BlockContainer& c, const ItemStack& item, int face) {
            std::vector<int> slots;
            if (c.kind == container::Crafter) {
                for (int i = 0; i < 9; ++i)
                    if (!(c.crafterDisabled & (1u << i)) && (c.slots[i].Empty() || c.slots[i].Same(item)))
                        slots.push_back(i);
                std::ranges::stable_sort(slots, [&](int a, int b) {
                    return c.slots[a].count < c.slots[b].count;
                });
            } else if (container::GeneralStorage(c.kind)) {
                if (c.kind == container::Shulker && container::ShulkerName(ItemName(item.networkId)))
                    return slots;
                for (size_t i = 0; i < c.slots.size(); ++i)
                    slots.push_back(static_cast<int>(i));
            } else if (c.kind >= 2 && c.kind <= 4) {
                if (face == 1)
                    slots.push_back(0);
                else if (face != 0 && (Recipes::FuelTicks(ItemName(item.networkId)) > 0 ||
                                       ItemName(item.networkId) == "minecraft:bucket"))
                    slots.push_back(1);
            } else if (c.kind == 13) {
                const auto name = ItemName(item.networkId);
                if (face == 1 && BrewIngredient(item.networkId))
                    slots.push_back(0);
                else if (face != 0 && face != 1) {
                    if (name == "minecraft:blaze_powder")
                        slots.push_back(4);
                    if (name == "minecraft:potion" || name == "minecraft:splash_potion" ||
                        name == "minecraft:lingering_potion" || name == "minecraft:glass_bottle")
                        slots.insert(slots.end(), {1, 2, 3});
                }
            }
            return slots;
        }
        std::vector<int> OutputSlots(const Server::BlockContainer& c) {
            std::vector<int> slots;
            if (container::GeneralStorage(c.kind)) {
                for (size_t i = 0; i < c.slots.size(); ++i)
                    slots.push_back(static_cast<int>(i));
            } else if (c.kind >= 2 && c.kind <= 4) {
                slots.push_back(2);
                if (ItemName(c.slots[1].networkId) == "minecraft:bucket")
                    slots.push_back(1);
            } else if (c.kind == 13)
                slots = {1, 2, 3};
            return slots;
        }
        bool AllEmpty(const Server::BlockContainer& c) {
            return std::ranges::all_of(c.slots, [](const ItemStack& s) {
                return s.Empty();
            });
        }
    }

    void Server::TickAutomation() {
        // The snapshot permits lazy destination creation without invalidating
        // an unordered_map iterator. Transfers are all on the server thread.
        std::vector<Redstone::Pos> machines;
        bool haveHoppers = false;
        for (auto& [key, c] : containers)
            if (container::Automation(c.kind)) {
                const auto* world = LoadedWorld(c.dimension);
                if (!world || !world->Column(c.x >> 4, c.z >> 4))
                    continue;
                machines.push_back({c.dimension, c.x, c.y, c.z});
                if (c.kind == container::Hopper) {
                    haveHoppers = true;
                    if (c.transferCooldown > 0)
                        --c.transferCooldown;
                }
            }
        if (machines.empty())
            return;
        std::ranges::sort(machines);
        // Build a local index only when a hopper can collect items. Mark fully
        // collected entities empty until the pass ends so indices stay valid.
        std::unordered_map<int64_t, std::vector<size_t>> loose;
        if (haveHoppers)
            for (size_t i = 0; i < itemEntities.size(); ++i) {
                const auto& e = itemEntities[i];
                const int x = static_cast<int>(std::floor(e.x)), z = static_cast<int>(std::floor(e.z));
                const int y = static_cast<int>(std::floor(e.y));
                if (!e.stack.Empty()) {
                    loose[container::BlockKey(x, y, z, e.dimension)].push_back(i);
                    loose[container::BlockKey(x, y - 1, z, e.dimension)].push_back(i);
                }
            }
        const auto access = RedstoneWorld();
        const auto read = [&](Redstone::Pos p) {
            return access.read(p);
        };
        const auto at = [&](Redstone::Pos p) {
            return ContainerAt(p.dimension, p.x, p.y, p.z);
        };
        const auto offset = [](Redstone::Pos p, int f) {
            p.x += kFaces[f][0];
            p.y += kFaces[f][1];
            p.z += kFaces[f][2];
            return p;
        };
        std::set<Redstone::Pos> changed;
        const auto dirty = [&](BlockContainer& c) {
            changed.insert({c.dimension, c.x, c.y, c.z});
        };
        // Return the number accepted. Transfer only compatible stacks, including
        // all metadata; mutate neither side until a valid destination is found.
        const auto insertOne = [&](BlockContainer& dest, const ItemStack& stack, int count, int face) {
            if (stack.Empty() || count <= 0)
                return 0;
            const auto slots = InputSlots(dest, stack, face);
            const bool wasEmpty = AllEmpty(dest);
            int left = count;
            if (dest.kind == container::Crafter) {
                // Crafters fill enabled empty cells first and balance matching
                // stacks rather than packing the first occupied cell.
                while (left > 0) {
                    int choice = -1;
                    for (int i : slots)
                        if ((dest.slots[i].Empty() || dest.slots[i].Same(stack)) &&
                            dest.slots[i].count < MaxStack(stack.networkId) &&
                            (choice < 0 || dest.slots[i].count < dest.slots[choice].count))
                            choice = i;
                    if (choice < 0)
                        break;
                    auto& out = dest.slots[choice];
                    if (out.Empty()) {
                        out = stack;
                        out.count = 1;
                    } else
                        ++out.count;
                    out.stackId = NextAutomationStackId();
                    --left;
                }
                if (left != count)
                    dirty(dest);
                return count - left;
            }
            for (int pass = 0; pass < 2 && left > 0; ++pass)
                for (int slot : slots) {
                    auto& d = dest.slots[static_cast<size_t>(slot)];
                    if (pass == 0 && (d.Empty() || !d.Same(stack)))
                        continue;
                    if (pass == 1 && !d.Empty())
                        continue;
                    int limit = MaxStack(stack.networkId);
                    if (dest.kind == 13 && slot >= 1 && slot <= 3)
                        limit = 1;
                    const int accepted = std::min(left, limit - (d.Empty() ? 0 : d.count));
                    if (accepted <= 0)
                        continue;
                    if (d.Empty()) {
                        d = stack;
                        d.count = static_cast<uint16_t>(accepted);
                    } else
                        d.count = static_cast<uint16_t>(d.count + accepted);
                    d.stackId = NextAutomationStackId();
                    left -= accepted;
                    if (!left)
                        break;
                }
            if (left != count) {
                if (dest.kind == container::Hopper && wasEmpty)
                    dest.transferCooldown = std::max(dest.transferCooldown, 8);
                dirty(dest);
            }
            return count - left;
        };
        const auto insert = [&](BlockContainer& dest, const ItemStack& stack, int count, int face) {
            auto* other = ChestPartner(dest);
            if (!other)
                return dest.paired ? 0 : insertOne(dest, stack, count, face);
            auto& first = dest.pairLead ? dest : *other;
            auto& second = dest.pairLead ? *other : dest;
            const int n = insertOne(first, stack, count, face);
            return n + insertOne(second, stack, count - n, face);
        };
        const auto take = [&](BlockContainer& src, int slot, int count) {
            auto& s = src.slots[static_cast<size_t>(slot)];
            if (s.count <= count)
                s = {};
            else {
                s.count = static_cast<uint16_t>(s.count - count);
                s.stackId = NextAutomationStackId();
            }
            if ((src.kind >= 2 && src.kind <= 4 && slot == 0) || (src.kind == 13 && slot == 0))
                if (s.Empty())
                    src.cook = 0;
            dirty(src);
        };
        const auto transfer = [&](BlockContainer& src, BlockContainer& dest, const std::vector<int>& slots,
                                  int face) {
            if (&src == &dest)
                return false;
            const auto move = [&](BlockContainer& from, const std::vector<int>& available) {
                for (int i : available)
                    if (insert(dest, from.slots[static_cast<size_t>(i)], 1, face) > 0) {
                        take(from, i, 1);
                        return true;
                    }
                return false;
            };
            if (auto* other = ChestPartner(src)) {
                auto& first = src.pairLead ? src : *other;
                auto& second = src.pairLead ? *other : src;
                return move(first, OutputSlots(first)) || move(second, OutputSlots(second));
            }
            return !src.paired && move(src, slots);
        };
        for (const auto p : machines) {
            auto* c = at(p);
            const auto block = read(p);
            if (!c || !block || !container::Automation(c->kind))
                continue;
            const bool powered = redstone.Power(p, access) > 0;
            const int face = c->kind == container::Crafter ? CrafterFace(*block)
                                                           : NumberState(*block, "facing_direction", -1);
            if (face < 0 || face > 5)
                continue;
            const auto target = offset(p, face);
            if (c->kind == container::Hopper) {
                if (NumberState(*block, "toggle_bit") != powered)
                    ApplyBlock(p.dimension, p.x, p.y, p.z, BooleanState(*block, "toggle_bit", powered));
                if (powered || c->transferCooldown > 0)
                    continue;
                bool moved = false;
                if (auto* dest = at(target))
                    moved = transfer(*c, *dest, OutputSlots(*c), face ^ 1);
                const auto above = offset(p, 1);
                if (auto* src = at(above))
                    moved = transfer(*src, *c, OutputSlots(*src), 1) || moved;
                else if (const auto aboveBlock = read(above); aboveBlock && !BlockSolid(*aboveBlock)) {
                    if (const auto it = loose.find(container::BlockKey(p.x, p.y, p.z, p.dimension));
                        it != loose.end())
                        for (size_t i : it->second) {
                            auto& e = itemEntities[i];
                            if (e.stack.Empty() || e.y < p.y + 0.50 || e.y > p.y + 2.0)
                                continue;
                            const int got = insert(*c, e.stack, e.stack.count, 1);
                            if (!got)
                                continue;
                            e.stack.count = static_cast<uint16_t>(e.stack.count - got);
                            for (auto* player : PlayersIn(p.dimension)) {
                                player->HideItem(e.id);
                                if (!e.stack.Empty())
                                    player->ShowItem(e);
                            }
                            moved = true;
                            break;
                        }
                }
                if (moved)
                    c->transferCooldown = 8;
                continue;
            }
            if (c->kind == container::Crafter) {
                if (c->crafterAnimation > 0 && --c->crafterAnimation == 0)
                    ApplyBlock(p.dimension, p.x, p.y, p.z,
                               BooleanState(BlockAt(p.dimension, p.x, p.y, p.z), "crafting", false));
                const bool due = c->triggerDelay > 0 && --c->triggerDelay == 0;
                const auto current = BlockAt(p.dimension, p.x, p.y, p.z);
                const bool triggered = NumberState(current, "triggered_bit") != 0;
                if (powered != triggered) {
                    ApplyBlock(p.dimension, p.x, p.y, p.z, BooleanState(current, "triggered_bit", powered));
                    if (powered && c->triggerDelay == 0)
                        c->triggerDelay = 4;
                }
                if (!due || !read(target))
                    continue;
                auto match = MatchCrafter(c->slots);
                if (!match) {
                    for (auto* player : PlayersIn(p.dimension))
                        player->PlaySound("CrafterFail", p.x + .5, p.y + .5, p.z + .5);
                    continue;
                }
                for (int i = 0; i < 9; ++i)
                    if (match->consume[i])
                        take(*c, i, match->consume[i]);
                const auto& recipe = *match->recipe;
                auto* dest = at(target);
                const double dx = kFaces[face][0], dy = kFaces[face][1], dz = kFaces[face][2];
                const auto emit = [&](int16_t id, int count, int metadata) {
                    ItemStack out;
                    out.networkId = id;
                    out.count = static_cast<uint16_t>(count);
                    out.meta = static_cast<uint16_t>(metadata);
                    if (dest && dest != c && dest->kind != 14)
                        count -= insert(*dest, out, count, face ^ 1);
                    if (count > 0) {
                        out.count = static_cast<uint16_t>(count);
                        SpawnItem(out, p.x + .5 + dx * .7, p.y + .5 + dy * .7, p.z + .5 + dz * .7, dx * .2,
                                  dy * .2 + .1, dz * .2, 10, p.dimension);
                    }
                };
                emit(recipe.outputId, recipe.outputCount, recipe.outputData);
                for (const auto& by : recipe.byproducts)
                    emit(by.itemId, by.count, by.metadata);
                c->crafterAnimation = 8;
                ApplyBlock(p.dimension, p.x, p.y, p.z,
                           BooleanState(BlockAt(p.dimension, p.x, p.y, p.z), "crafting", true));
                for (auto* player : PlayersIn(p.dimension))
                    player->PlaySound("CrafterCraft", p.x + .5, p.y + .5, p.z + .5);
                continue;
            }
            // Dispensers and droppers fire once on a rising edge; the pending
            // action survives a short pulse and is delayed by four game ticks.
            const bool due = c->triggerDelay > 0 && --c->triggerDelay == 0;
            const bool triggered = NumberState(*block, "triggered_bit") != 0;
            if (powered != triggered) {
                ApplyBlock(p.dimension, p.x, p.y, p.z, BooleanState(*block, "triggered_bit", powered));
                if (powered && c->triggerDelay == 0)
                    c->triggerDelay = 4;
            }
            if (!due)
                continue;
            const auto destBlock = read(target);
            if (!destBlock)
                continue; // no item loss or implicit chunk generation
            std::vector<int> occupied;
            for (size_t i = 0; i < c->slots.size(); ++i)
                if (!c->slots[i].Empty())
                    occupied.push_back(static_cast<int>(i));
            if (occupied.empty())
                continue;
            const int slot =
                occupied[std::uniform_int_distribution<size_t>(0, occupied.size() - 1)(worldRng)];
            ItemStack one = c->slots[static_cast<size_t>(slot)];
            one.count = 1;
            if (c->kind == container::Dropper) {
                if (auto* dest = at(target); dest && dest->kind != 14) {
                    if (insert(*dest, one, 1, face ^ 1))
                        take(*c, slot, 1);
                    continue; // a full container must not cause ejection
                }
            }
            const double dx = kFaces[face][0], dy = kFaces[face][1], dz = kFaces[face][2];
            const double x = p.x + 0.5 + dx * 0.7, y = p.y + 0.5 + dy * 0.7, z = p.z + 0.5 + dz * 0.7;
            bool fired = false;
            if (c->kind == container::Dispenser) {
                const auto name = ItemName(one.networkId);
                auto& catalog = BlockCatalog::Instance();
                auto* world = LoadedWorld(p.dimension);
                const auto blockName = BlockRegistry::Instance().Name(*destBlock);
                const bool water = blockName == "minecraft:water" || blockName == "minecraft:flowing_water";
                const bool lava = blockName == "minecraft:lava" || blockName == "minecraft:flowing_lava";
                auto replaceWith = [&](std::string_view result) {
                    const auto* item = catalog.ItemByName(std::string(result));
                    if (!item)
                        return false;
                    take(*c, slot, 1);
                    ItemStack returned;
                    returned.networkId = item->networkId;
                    returned.count = 1;
                    auto& src = c->slots[static_cast<size_t>(slot)];
                    if (src.Empty()) {
                        src = returned;
                        src.stackId = NextAutomationStackId();
                        dirty(*c);
                    } else if (!insert(*c, returned, 1, 1))
                        SpawnItem(returned, x, y, z, dx * .2, dy * .2 + .1, dz * .2, 10, p.dimension);
                    return true;
                };
                // Dispenser buckets operate on the block directly in front, not a ray.
                // Handle source fluids, waterlogged targets and empty positions; blocked
                // full buckets follow the normal ejection path, as observed in BDS.
                if (name == "minecraft:bucket" && world) {
                    if ((water || lava) && NumberState(*destBlock, "liquid_depth", -1) == 0) {
                        if (replaceWith(water ? "minecraft:water_bucket" : "minecraft:lava_bucket")) {
                            ApplyBlock(p.dimension, target.x, target.y, target.z, 0);
                            continue;
                        }
                    } else if (waterlog::Holds(*destBlock) &&
                               world->GetLiquid(target.x, target.y, target.z) != 0) {
                        if (replaceWith("minecraft:water_bucket")) {
                            SetLiquidAt(p.dimension, target.x, target.y, target.z, 0);
                            FluidNeighbourChanged(p.dimension, target.x, target.y, target.z);
                            continue;
                        }
                    }
                }
                if ((name == "minecraft:water_bucket" || name == "minecraft:lava_bucket") && world) {
                    const bool isWater = name == "minecraft:water_bucket";
                    const bool waterlogTarget = isWater && *destBlock != 0 && waterlog::Holds(*destBlock) &&
                                                world->GetLiquid(target.x, target.y, target.z) == 0;
                    if (*destBlock == 0 || waterlogTarget) {
                        const auto id = catalog.Resolve(isWater ? "minecraft:water[liquid_depth=0]"
                                                                : "minecraft:lava[liquid_depth=0]");
                        if (id && replaceWith("minecraft:bucket")) {
                            if (isWater && p.dimension == kNether) {
                                for (auto* player : PlayersIn(p.dimension))
                                    player->PlaySound("Fizz", x, y, z);
                            } else if (waterlogTarget) {
                                SetLiquidAt(p.dimension, target.x, target.y, target.z, waterlog::Water());
                                FluidNeighbourChanged(p.dimension, target.x, target.y, target.z);
                            } else
                                ApplyBlock(p.dimension, target.x, target.y, target.z, id);
                            continue;
                        }
                    }
                }
                if (name == "minecraft:flint_and_steel") {
                    bool lit = false;
                    if (blockName == "minecraft:tnt") {
                        ApplyBlock(p.dimension, target.x, target.y, target.z, 0);
                        MobsIn(p.dimension).SpawnPrimedTnt(target.x + .5, target.y, target.z + .5, 80);
                        lit = true;
                    } else if (*destBlock == 0)
                        lit = TryLightPortal(p.dimension, target.x, target.y, target.z) ||
                              LightFire(p.dimension, target.x, target.y, target.z);
                    if (lit) {
                        auto& tool = c->slots[static_cast<size_t>(slot)];
                        const int maximum = MaxDurability(tool.networkId);
                        if (maximum > 0 && ++tool.damage >= maximum)
                            take(*c, slot, 1);
                        else {
                            tool.stackId = NextAutomationStackId();
                            dirty(*c);
                        }
                        for (auto* player : PlayersIn(p.dimension))
                            player->PlaySound("Ignite", x, y, z);
                    }
                    continue; // do not eject a failed ignition tool
                }
                if (name.ends_with("_spawn_egg") && !BlockSolid(*destBlock)) {
                    const auto mob = name.substr(0, name.size() - 10);
                    if (MobRegistry::Instance().Find(mob)) {
                        if (MobsIn(p.dimension).Spawn(mob, target.x + .5, target.y, target.z + .5, true))
                            take(*c, slot, 1);
                        continue;
                    }
                }
                int shot = -1;
                if (name == "minecraft:arrow" && one.meta == 0)
                    shot = projectile::Arrow;
                else if (name == "minecraft:snowball")
                    shot = projectile::Snowball;
                else if (name == "minecraft:egg")
                    shot = projectile::Egg;
                else if (name == "minecraft:experience_bottle")
                    shot = projectile::XpBottle;
                if (shot >= 0) {
                    MobsIn(p.dimension)
                        .SpawnProjectile(shot, x, y, z, dx * 1.1, dy * 1.1, dz * 1.1, 0,
                                         shot == projectile::Arrow);
                    fired = true;
                } else if (name == "minecraft:tnt" && !BlockSolid(*destBlock)) {
                    MobsIn(p.dimension).SpawnPrimedTnt(target.x + 0.5, target.y, target.z + 0.5, 80);
                    fired = true;
                }
            }
            // Generic items are emitted, not inserted, by dispensers. Special
            // dispenser actions not yet implemented currently use this path.
            if (!fired)
                SpawnItem(one, x, y, z, dx * 0.2, dy * 0.2 + 0.1, dz * 0.2, 10, p.dimension);
            take(*c, slot, 1);
        }
        for (auto p : changed)
            if (auto* c = at(p))
                PushContainer(*c, true);
        if (haveHoppers)
            std::erase_if(itemEntities, [](const ItemEntity& e) {
                return e.stack.Empty();
            });
    }

    void Server::TickContainers() {
        for (auto& [key, c] : containers) {
            // Do not cook or discard items in an unloaded column.
            const auto* loaded = LoadedWorld(c.dimension);
            if (!loaded || !loaded->Column(c.x >> 4, c.z >> 4))
                continue;
            if (c.kind == 13) {
                TickBrewing(c);
                continue;
            }
            if (c.kind == 14) {
                const std::string block = BlockRegistry::Instance().Name(BlockAt(c.dimension, c.x, c.y, c.z));
                if (!block.contains("campfire")) {
                    for (ItemStack& s : c.slots)
                        if (!s.Empty())
                            SpawnItem(s, c.x + 0.5, c.y + 0.5, c.z + 0.5, 0, 0.1, 0, 10, c.dimension);
                    c.slots.assign(4, ItemStack{});
                    continue;
                }
                const bool lit =
                    BlockRegistry::Instance().Name(BlockAt(c.dimension, c.x, c.y, c.z)) == block &&
                    BlockCatalog::Instance()
                            .StateText(BlockAt(c.dimension, c.x, c.y, c.z))
                            .find("extinguished=1") == std::string::npos;
                for (size_t i = 0; i < 4; i++) {
                    ItemStack& s = c.slots[i];
                    if (s.Empty() || !lit || ++c.timers[i] < 600)
                        continue;
                    if (const SmeltRecipe* r = Recipes::Instance().Smelt(ItemName(s.networkId), 3, s.meta)) {
                        ItemStack cooked;
                        cooked.networkId = r->outputId;
                        cooked.count = static_cast<uint16_t>(r->outputCount);
                        cooked.meta = static_cast<uint16_t>(r->outputData);
                        SpawnItem(cooked, c.x + 0.5, c.y + 1.0, c.z + 0.5, 0, 0.1, 0, 10, c.dimension);
                    }
                    s = ItemStack{};
                    c.timers[i] = 0;
                }
                continue;
            }
            if (c.kind < 2 || c.kind > 4)
                continue;
            const int station = c.kind - 2;
            const int cookTime = station == 0 ? 200 : 100;
            ItemStack& in = c.slots[0];
            ItemStack& fuel = c.slots[1];
            ItemStack& out = c.slots[2];
            const SmeltRecipe* recipe =
                in.Empty() ? nullptr : Recipes::Instance().Smelt(ItemName(in.networkId), station, in.meta);
            ItemStack expected;
            if (recipe) {
                expected.networkId = recipe->outputId;
                expected.meta = static_cast<uint16_t>(recipe->outputData);
                expected.count = static_cast<uint16_t>(recipe->outputCount);
            }
            const bool room =
                recipe && (out.Empty() || (out.Same(expected) &&
                                           out.count + recipe->outputCount <= MaxStack(out.networkId)));
            bool changed = false;
            const bool wasLit = c.burn > 0;
            if (c.burn > 0)
                c.burn--;
            if (c.burn == 0 && room && !fuel.Empty()) {
                const std::string fuelName = ItemName(fuel.networkId);
                const int ticks = Recipes::FuelTicks(fuelName) / (station == 0 ? 1 : 2);
                if (ticks > 0) {
                    c.burn = c.burnMax = ticks;
                    if (Bare(fuelName) == "lava_bucket") {
                        if (const CatalogItem* bucket =
                                BlockCatalog::Instance().ItemByName("minecraft:bucket"))
                            fuel.networkId = bucket->networkId;
                    } else if (--fuel.count == 0) {
                        fuel = ItemStack{};
                    }
                    changed = true;
                }
            }
            if (c.burn > 0 && room) {
                if (++c.cook >= cookTime) {
                    c.cook = 0;
                    if (out.Empty()) {
                        out = expected;
                    } else {
                        out.count = static_cast<uint16_t>(out.count + recipe->outputCount);
                    }
                    if (--in.count == 0)
                        in = ItemStack{};
                    changed = true;
                }
            } else if (c.cook > 0) {
                c.cook = std::max(0, c.cook - 2);
            }
            const bool lit = c.burn > 0;
            ChunkManager* world = LoadedWorld(c.dimension);
            if (lit != wasLit && world && world->Peek({c.x >> 4, c.z >> 4})) {
                const uint16_t block = world->GetBlock(c.x, c.y, c.z);
                std::string text = BlockCatalog::Instance().StateText(block);
                const std::string name = text.substr(0, text.find('['));
                const std::string bare = Bare(name);
                std::string target = bare;
                if (lit && !bare.starts_with("lit_"))
                    target = "lit_" + bare;
                if (!lit && bare.starts_with("lit_"))
                    target = bare.substr(4);
                if (target != bare)
                    ApplyBlock(
                        c.dimension, c.x, c.y, c.z,
                        BlockCatalog::Instance().Resolve("minecraft:" + target + text.substr(name.size())));
            }
            if (changed)
                for (ItemStack& s : c.slots)
                    if (!s.Empty())
                        s.stackId = static_cast<int32_t>(tick & 0x7FFFFFFF) +
                                    static_cast<int32_t>(&s - c.slots.data());
            if (changed || (lit && tick % 5 == 0) || lit != wasLit)
                PushContainer(c, changed);
        }
    }

    namespace {
        const char* BlockEntityId(int kind) {
            switch (kind) {
            case 0:
                return "Chest";
            case 1:
                return "Barrel";
            case 2:
                return "Furnace";
            case 3:
                return "BlastFurnace";
            case 4:
                return "Smoker";
            case 13:
                return "BrewingStand";
            case 14:
                return "Campfire";
            case container::Hopper:
                return "Hopper";
            case container::Dropper:
                return "Dropper";
            case container::Dispenser:
                return "Dispenser";
            case container::Shulker:
                return "ShulkerBox";
            case container::Crafter:
                return "Crafter";
            default:
                return "";
            }
        }

        int KindOfBlockEntity(const std::string& id) {
            if (id == "Chest")
                return 0;
            if (id == "Barrel")
                return 1;
            if (id == "Furnace")
                return 2;
            if (id == "BlastFurnace")
                return 3;
            if (id == "Smoker")
                return 4;
            if (id == "BrewingStand")
                return 13;
            if (id == "Campfire")
                return 14;
            if (id == "Hopper")
                return container::Hopper;
            if (id == "Dropper")
                return container::Dropper;
            if (id == "Dispenser")
                return container::Dispenser;
            if (id == "ShulkerBox")
                return container::Shulker;
            if (id == "Crafter")
                return container::Crafter;
            return -1;
        }
    }

    void Server::SaveContainers() {
        if (!storage)
            return;
        std::map<std::tuple<int, int, int>, std::vector<nbt::Value>> byChunk;
        for (const auto& key : blockEntityChunks)
            byChunk[key];
        for (const auto& [key, c] : containers) {
            const char* id = BlockEntityId(c.kind);
            if (!*id)
                continue;
            nbt::Value e = nbt::Value::Make(nbt::Compound);
            e.SetString("id", id);
            e.SetInt("x", c.x);
            e.SetInt("y", c.y);
            e.SetInt("z", c.z);
            e.SetByte("isMovable", 1);
            e.Set("Items", ItemListToNbt(c.slots));
            if (!c.modData.empty())
                e.SetString("PerliteMachineData", c.modData);
            if (c.kind == 0) {
                e.SetByte("Findable", 0);
                if (c.paired) {
                    e.SetByte("pairlead", c.pairLead ? 1 : 0);
                    e.SetInt("pairx", c.pairX);
                    e.SetInt("pairz", c.pairZ);
                }
            }
            if (c.kind == container::Shulker) {
                e.SetByte("facing", static_cast<int8_t>(c.facing));
                e.SetByte("Findable", 0);
                if (!c.boxItem.name.empty())
                    e.SetString("CustomName", c.boxItem.name);
                if (!c.boxItem.Empty())
                    e.Set("PerliteBoxItem", ItemToNbt(c.boxItem, 0));
            }
            if (c.kind == container::Crafter)
                e.SetShort("disabled_slots", static_cast<int16_t>(c.crafterDisabled));
            if (c.kind == container::Hopper)
                e.SetInt("TransferCooldown", c.transferCooldown);
            if (c.kind >= 2 && c.kind <= 4) {
                e.SetShort("BurnTime", static_cast<int16_t>(c.burn));
                e.SetShort("BurnDuration", static_cast<int16_t>(c.burnMax));
                e.SetShort("CookTime", static_cast<int16_t>(c.cook));
            } else if (c.kind == 13) {
                e.SetShort("CookTime", static_cast<int16_t>(c.cook));
                e.SetShort("FuelAmount", static_cast<int16_t>(c.burn));
                e.SetShort("FuelTotal", static_cast<int16_t>(c.burnMax));
            } else if (c.kind == 14) {
                for (size_t i = 0; i < c.timers.size(); ++i) {
                    const std::string suffix = std::to_string(i + 1);
                    e.SetInt("ItemTime" + suffix, c.timers[i]);
                    if (!c.slots[i].Empty())
                        e.Set("Item" + suffix, ItemToNbt(c.slots[i], static_cast<int>(i)));
                }
            }
            byChunk[{c.dimension, c.x >> 4, c.z >> 4}].push_back(std::move(e));
        }
        blockEntityChunks.clear();
        for (auto& [key, list] : byChunk) {
            const auto [dim, cx, cz] = key;
            // Retain unrelated block actors when saving a container in an imported world.
            for (auto& saved : storage->LoadBlockEntities(dim, {cx, cz}))
                if (KindOfBlockEntity(saved.String("id")) < 0)
                    list.push_back(std::move(saved));
            storage->SaveBlockEntities(dim, {cx, cz}, list);
            if (!list.empty())
                blockEntityChunks.insert(key);
        }
    }

    void Server::LoadContainers(int dimension, ChunkPos pos) {
        if (!storage)
            return;
        for (const nbt::Value& e : storage->LoadBlockEntities(dimension, pos)) {
            const int kind = KindOfBlockEntity(e.String("id"));
            if (kind < 0)
                continue;
            const int x = static_cast<int>(e.Int("x")), y = static_cast<int>(e.Int("y")),
                      z = static_cast<int>(e.Int("z"));
            const auto range = RangeOf(dimension);
            if ((x >> 4) != pos.x || (z >> 4) != pos.z || y < range.minY || y > range.MaxY() ||
                ContainerKindOf(BlockRegistry::Instance().Name(BlockAt(dimension, x, y, z))) != kind)
                continue;
            auto [it, fresh] = containers.try_emplace(container::BlockKey(x, y, z, dimension));
            if (!fresh)
                continue;
            BlockContainer& c = it->second;
            c.kind = kind;
            c.dimension = dimension;
            c.x = x;
            c.y = y;
            c.z = z;
            c.slots.assign(container::Slots(kind), ItemStack{});
            if (auto data = e.String("PerliteMachineData"); data.size() <= 4096)
                c.modData = std::move(data);
            if (kind == container::Hopper)
                c.transferCooldown = static_cast<int>(std::clamp<int64_t>(e.Int("TransferCooldown"), 0, 8));
            ItemListFromNbt(e.Find("Items"), nullptr, c.slots);
            if (kind == container::Crafter) {
                c.crafterDisabled = static_cast<uint16_t>(e.Int("disabled_slots")) & 0x1ff;
                for (int i = 0; i < 9; ++i)
                    if (!c.slots[i].Empty())
                        c.crafterDisabled &= static_cast<uint16_t>(~(1u << i));
                c.crafterAnimation = NumberState(BlockAt(dimension, x, y, z), "crafting") ? 1 : 0;
            }
            if (kind == 0 && e.Find("pairx") && e.Find("pairz")) {
                c.pairX = static_cast<int>(e.Int("pairx"));
                c.pairZ = static_cast<int>(e.Int("pairz"));
                c.paired = std::abs(static_cast<int64_t>(c.pairX) - x) +
                               std::abs(static_cast<int64_t>(c.pairZ) - z) ==
                           1;
                c.pairLead = e.Int("pairlead") != 0;
            }
            if (kind == container::Shulker) {
                c.facing = static_cast<int>(std::clamp<int64_t>(e.Int("facing", 1), 0, 5));
                if (const auto* saved = e.Find("PerliteBoxItem"))
                    ItemFromNbt(*saved, nullptr, c.boxItem);
                if (const auto* def = BlockCatalog::Instance().ItemByName(
                        BlockRegistry::Instance().Name(BlockAt(dimension, x, y, z)))) {
                    c.boxItem.networkId = def->networkId;
                    c.boxItem.count = 1;
                }
                c.boxItem.name = e.String("CustomName", c.boxItem.name);
            }
            if (kind == 14) {
                for (size_t i = 0; i < c.timers.size(); ++i) {
                    const auto suffix = std::to_string(i + 1);
                    if (const auto* item = e.Find("Item" + suffix))
                        ItemFromNbt(*item, nullptr, c.slots[i]);
                    c.timers[i] = static_cast<int>(std::clamp<int64_t>(e.Int("ItemTime" + suffix), 0, 600));
                }
            }
            c.burn = static_cast<int>(
                std::clamp<int64_t>(e.Int(kind == 13 ? "FuelAmount" : "BurnTime"), 0, 32767));
            c.burnMax = static_cast<int>(
                std::clamp<int64_t>(e.Int(kind == 13 ? "FuelTotal" : "BurnDuration"), 0, 32767));
            c.cook = static_cast<int>(std::clamp<int64_t>(e.Int("CookTime"), 0, 400));
            c.lit = c.burn > 0;
            blockEntityChunks.insert({dimension, pos.x, pos.z});
            if (kind == container::Shulker || kind == container::Crafter || (kind == 0 && c.paired))
                for (auto* viewer : PlayersIn(dimension))
                    if (viewer->HasSent(pos))
                        SendContainerActor(*viewer, x, y, z);
        }
    }
}

#include "world/actor/ActorManager.hpp"
#include "world/loot/Loot.hpp"
#include "world/level/chunk/ChunkManager.hpp"
#include "world/level/structure/Templates.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace perlin::server {
    namespace {
        // Chest loot tables the built-in data lacks come from the structure pack's loot_tables
        // folder (the same Bedrock pack the templates come from).
        bool EnsureLootTable(const ServerConfig& config, const std::string& key) {
            if (LootTables::Instance().Has(key))
                return true;
            // Loot tables come from the structure pack when one is installed, else from the vanilla behavior pack.
            const std::vector<std::string> roots = [&] {
                std::vector<std::string> out;
                if (const auto store = structure::TemplateStore::Find(config.referencePack, config.dataDir))
                    out.push_back(std::filesystem::path(store->Directory()).parent_path().string());
                return out;
            }();
            std::ifstream in;
            for (const std::string& root : roots) {
                in = std::ifstream(std::filesystem::path(root) / "loot_tables" / (key + ".json"));
                if (in)
                    break;
            }
            if (!in)
                return false;
            std::stringstream text;
            text << in.rdbuf();
            std::string error;
            // Legacy parser only handles the Java schema. Do not silently install
            // unsupported native Bedrock functions as a Java override.
            const auto document = json::Document::Parse(text.str());
            const json::View root = json::Root(document);
            if (!document)
                return false;
            const auto& pools = root["pools"];
            const auto hasNative = [](const auto& self, json::View v) -> bool {
                if (v.isObject()) {
                    if (v["functions"].isArray() || v["conditions"].isArray() ||
                        v["type"].str() == "loot_table")
                        return true;
                    for (const auto& [k, c] : v.members())
                        if (self(self, c))
                            return true;
                }
                if (v.isArray())
                    for (const auto& c : v.items())
                        if (self(self, c))
                            return true;
                return false;
            };
            if (!pools.isArray() || hasNative(hasNative, root))
                return false;
            return LootTables::Instance().Override(key, text.str(), error);
        }
    }

    // A newly generated chunk's structure leftovers: chests are filled from their loot tables (the
    // items scattered over the slots, as the game does) and the structure's mobs appear.
    void Server::ConsumeGenerated(int dimension, ChunkPos pos) {
        ChunkManager* world = LoadedWorld(dimension);
        if (!world)
            return;
        const auto entry = world->Peek(pos);
        if (!entry)
            return;
        if (entry->column.generatedNow) {
            entry->column.generatedNow = false;
            ContentOnNewChunk(dimension, pos, entry->column);
        }
        std::vector<GeneratedExtra> extras = std::move(entry->column.generated);
        entry->column.generated.clear();
        SettleSpawn(dimension, pos);
        if (bonusPending && dimension == kOverworld && pos.x == (spawnX >> 4) && pos.z == (spawnZ >> 4)) {
            bonusPending = false;
            PlaceBonusChest(pos, extras);
        }
        if (extras.empty())
            return;
        for (const GeneratedExtra& e : extras) {
            if (e.kind == GeneratedExtra::Loot) {
                const int kind =
                    ContainerKindOf(BlockRegistry::Instance().Name(BlockAt(dimension, e.x, e.y, e.z)));
                if (kind < 0 || kind > 1)
                    continue;
                auto [it, fresh] = containers.try_emplace(container::BlockKey(e.x, e.y, e.z, dimension));
                BlockContainer& c = it->second;
                if (!fresh)
                    continue; // Never erase an inventory already attached to this position.
                c.kind = kind;
                c.dimension = dimension;
                c.x = e.x;
                c.y = e.y;
                c.z = e.z;
                c.slots.assign(27, ItemStack{});
                LootContext ctx;
                ctx.rng = &worldRng;
                std::vector<int> free;
                for (int i = 0; i < 27; i++)
                    free.push_back(i);
                std::shuffle(free.begin(), free.end(), worldRng);
                bedrockloot::Context nativeContext;
                nativeContext.difficulty = config.difficulty;
                if (auto native = bedrockloot::Roll(e.text, nativeContext, worldRng)) {
                    for (const auto& stack : *native) {
                        if (free.empty())
                            break;
                        c.slots[static_cast<size_t>(free.back())] = stack;
                        free.pop_back();
                    }
                    blockEntityChunks.insert({dimension, pos.x, pos.z});
                    continue;
                }
                if (!EnsureLootTable(config, e.text)) {
                    LogWarn("No supported loot table for generated container: " + e.text);
                    blockEntityChunks.insert({dimension, pos.x, pos.z});
                    continue;
                }
                for (const LootDrop& d : LootTables::Instance().Roll(e.text, ctx)) {
                    const CatalogItem* item = BlockCatalog::Instance().ItemByName(d.item);
                    if (!item || free.empty())
                        continue;
                    for (int left = d.count; left > 0 && !free.empty();) {
                        ItemStack stack;
                        stack.networkId = item->networkId;
                        stack.count =
                            static_cast<uint16_t>(std::min(left, std::max(1, MaxStack(item->networkId))));
                        left -= stack.count;
                        c.slots[static_cast<size_t>(free.back())] = stack;
                        free.pop_back();
                    }
                }
                blockEntityChunks.insert({dimension, pos.x, pos.z});
            } else {
                std::string id = e.text;
                if (id == "minecraft:villager")
                    id = "minecraft:villager_v2";
                if (id == "minecraft:zombie_villager")
                    id = "minecraft:zombie_villager_v2";
                MobsIn(dimension).Spawn(id, e.x + 0.5, e.y, e.z + 0.5, true);
            }
        }
    }

    // The Bonus Chest: a chest of starting items on the ground somewhere in the spawn chunk, with a torch
    // on each open side, as the game's bonus chest feature places it. Its items roll from the vanilla
    // chests/spawn_bonus_chest loot table when the chest is filled below.
    void Server::PlaceBonusChest(ChunkPos pos, std::vector<GeneratedExtra>& extras) {
        ChunkManager& world = World(kOverworld);
        const DimensionRange range = RangeOf(kOverworld);
        const BlockRegistry& registry = BlockRegistry::Instance();
        const auto named = [&](uint16_t id, std::string_view part) {
            return registry.Name(id).contains(part);
        };
        std::vector<int> columns(256);
        for (int i = 0; i < 256; i++)
            columns[static_cast<size_t>(i)] = i;
        std::shuffle(columns.begin(), columns.end(), worldRng);
        for (const int c : columns) {
            const int x = pos.x * 16 + (c & 15), z = pos.z * 16 + (c >> 4);
            int ground = range.minY - 1;
            for (int y = range.MaxY(); y >= range.minY; y--) {
                const uint16_t id = world.GetBlock(x, y, z);
                if (id == BlockRegistry::kAir || named(id, "leaves"))
                    continue;
                if (named(id, "water") || named(id, "lava"))
                    break;
                if (BlockSolid(id)) {
                    ground = y;
                    break;
                }
            }
            const int y = ground + 1;
            if (ground < range.minY || y > range.MaxY() || world.GetBlock(x, y, z) != BlockRegistry::kAir)
                continue;
            const uint16_t chest = BlockCatalog::Instance().DefaultBlock("minecraft:chest");
            const uint16_t torch = BlockCatalog::Instance().DefaultBlock("minecraft:torch");
            SetBlockIn(kOverworld, x, y, z, chest);
            static const int kSides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& side : kSides) {
                const int tx = x + side[0], tz = z + side[1];
                if (!world.Peek({tx >> 4, tz >> 4}))
                    continue;
                if (world.GetBlock(tx, y, tz) == BlockRegistry::kAir &&
                    BlockSolid(world.GetBlock(tx, y - 1, tz)))
                    SetBlockIn(kOverworld, tx, y, tz, torch);
            }
            extras.push_back({GeneratedExtra::Loot, x, y, z, "chests/spawn_bonus_chest"});
            LogInfo("Bonus chest at " + std::to_string(x) + ", " + std::to_string(y) + ", " +
                    std::to_string(z));
            return;
        }
    }

    // A brewing stand: blaze powder gives twenty brews; a brew takes twenty seconds and turns each
    // bottle the ingredient fits into the next potion.
    void Server::TickBrewing(BlockContainer& c) {
        if (c.slots.size() != 5)
            return;
        ItemStack& ingredient = c.slots[0];
        ItemStack& fuel = c.slots[4];
        const auto brewsAny = [&] {
            if (ingredient.Empty())
                return false;
            for (int i = 1; i <= 3; i++) {
                int16_t item;
                uint16_t meta;
                if (!c.slots[static_cast<size_t>(i)].Empty() &&
                    BrewResult(c.slots[static_cast<size_t>(i)].networkId,
                               c.slots[static_cast<size_t>(i)].meta, ingredient.networkId, item, meta))
                    return true;
            }
            return false;
        };
        bool changed = false;
        if (c.burn <= 0 && !fuel.Empty() && ItemName(fuel.networkId) == "minecraft:blaze_powder" &&
            brewsAny()) {
            c.burn = c.burnMax = 20;
            if (--fuel.count == 0)
                fuel = ItemStack{};
            changed = true;
        }
        if (brewsAny() && c.burn > 0) {
            if (c.cook == 0)
                c.cook = 400;
            if (--c.cook == 0) {
                for (int i = 1; i <= 3; i++) {
                    ItemStack& bottle = c.slots[static_cast<size_t>(i)];
                    int16_t item;
                    uint16_t meta;
                    if (!bottle.Empty() &&
                        BrewResult(bottle.networkId, bottle.meta, ingredient.networkId, item, meta)) {
                        bottle.networkId = item;
                        bottle.meta = meta;
                    }
                }
                const std::string used = ItemName(ingredient.networkId);
                if (--ingredient.count == 0)
                    ingredient = ItemStack{};
                c.burn--;
                changed = true;
                (void)used;
            }
        } else if (c.cook > 0) {
            c.cook = 0;
            changed = true;
        }
        if (changed)
            redstone.Notify({c.dimension, c.x, c.y, c.z});
        for (Session* s : PlayersIn(c.dimension)) {
            if (s->openContainer != container::BlockKey(c.x, c.y, c.z, c.dimension))
                continue;
            if (changed) {
                s->Inventory().container = c.slots;
                s->SendWindowContents(proto::ContainerSlotType::BrewingInput, c.slots);
            }
            s->SendWindowData(0, c.cook);
            s->SendWindowData(1, c.burn);
            s->SendWindowData(2, c.burnMax);
        }
    }
}
