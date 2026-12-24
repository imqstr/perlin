#include "world/container/kind/Dispenser.hpp"

#include "network/session/Session.hpp"
#include "server/blocks/BlockRules.hpp"
#include "server/blocks/Fire.hpp"
#include "server/blocks/Fluids.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/DroppedItems.hpp"
#include "server/level/Portals.hpp"
#include "server/player/PlayerList.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/block/Waterlog.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

namespace perlin::server {
    namespace {
        constexpr int kDelay = 4;
    }

    DropperBehaviour::DropperBehaviour(const Shape& shape, BlockWorld& blocks, Containers& containers,
                                       DroppedItems& items)
        : StorageBehaviour(shape), blocks(blocks), containers(containers), items(items),
          transfer(containers) {}

    void DropperBehaviour::Run(BlockContainer& c, uint16_t block, bool powered) {
        const auto& all = bedrock::Blocks::Get();
        const auto facing = all.Int(block, "facing_direction");
        if (!facing || *facing < 0 || *facing > 5)
            return;
        const bool due = c.triggerDelay > 0 && --c.triggerDelay == 0;
        if (all.Flag(block, "triggered_bit") != powered) {
            blocks.Write(c.at, all.With(block, "triggered_bit", powered));
            if (powered && c.triggerDelay == 0)
                c.triggerDelay = kDelay;
        }
        if (!due || !blocks.Read(c.at.Beside(*facing)))
            return;
        std::vector<int> filled;
        for (size_t i = 0; i < c.slots.size(); ++i)
            if (!c.slots[i].Empty())
                filled.push_back(static_cast<int>(i));
        if (filled.empty())
            return;
        const auto& way = kFaceOffsets[static_cast<size_t>(*facing)];
        Fire(c, filled[std::uniform_int_distribution<size_t>(0, filled.size() - 1)(rng)],
             {*facing,
              c.at.Beside(*facing),
              c.at.x + 0.5 + way[0] * 0.7,
              c.at.y + 0.5 + way[1] * 0.7,
              c.at.z + 0.5 + way[2] * 0.7,
              {static_cast<double>(way[0]), static_cast<double>(way[1]), static_cast<double>(way[2])}});
    }

    // Into the container in front; a full one keeps the item from being thrown.
    void DropperBehaviour::Fire(BlockContainer& c, int slot, const Nozzle& nozzle) {
        BlockContainer* to = containers.At(nozzle.target);
        if (!to || to->kind == container::Campfire)
            return Eject(c, slot, nozzle);
        if (transfer.Insert(*to, c.slots[static_cast<size_t>(slot)], 1, nozzle.face ^ 1) > 0)
            transfer.Take(c, slot, 1);
    }

    void DropperBehaviour::Throw(const ItemStack& stack, const Nozzle& nozzle) {
        const auto& [dx, dy, dz] = nozzle.way;
        items.Spawn(stack,
                    {nozzle.target.dimension, nozzle.x, nozzle.y, nozzle.z, dx * .2, dy * .2 + .1, dz * .2});
    }

    void DropperBehaviour::Eject(BlockContainer& c, int slot, const Nozzle& nozzle) {
        ItemStack one = c.slots[static_cast<size_t>(slot)];
        one.count = 1;
        Throw(one, nozzle);
        transfer.Take(c, slot, 1);
    }

    DispenserBehaviour::DispenserBehaviour(const Shape& shape, BlockWorld& blocks, Containers& containers,
                                           DroppedItems& items, const PlayerList& players,
                                           ActorWorlds& actors, Fluids& fluids, server::Fire& fire,
                                           Portals& portals, const BlockRuleTable& rules)
        : DropperBehaviour(shape, blocks, containers, items), players(players), actors(actors),
          fluids(fluids), fire(fire), portals(portals), rules(rules) {}

    void DispenserBehaviour::Fire(BlockContainer& c, int slot, const Nozzle& nozzle) {
        const ItemStack stack = c.slots[static_cast<size_t>(slot)];
        const CatalogItem* item = BlockCatalog::Instance().ItemById(stack.networkId);
        const std::string name = item ? item->name : std::string();
        const BlockPos& at = nozzle.target;
        const bool open = !BlockSolid(blocks.Read(at).value_or(BlockRegistry::kAir));
        if (name == "minecraft:flint_and_steel")
            return Ignite(c, slot, nozzle);
        if ((name == "minecraft:bucket" && FillBucket(c, slot, nozzle)) ||
            (name == "minecraft:water_bucket" && PourBucket(c, slot, nozzle, false)) ||
            (name == "minecraft:lava_bucket" && PourBucket(c, slot, nozzle, true)))
            return;
        if (name.ends_with("_spawn_egg") && open) {
            const std::string mob = name.substr(0, name.size() - 10);
            if (MobRegistry::Instance().Find(mob)) {
                if (actors.In(at.dimension).Spawn(mob, at.x + .5, at.y, at.z + .5, true))
                    transfer.Take(c, slot, 1);
                return;
            }
        }
        if (container::ShulkerName(name)) {
            if (PlaceBox(stack, nozzle))
                transfer.Take(c, slot, 1);
            return;
        }
        if (name == "minecraft:tnt" && open)
            actors.In(at.dimension).SpawnPrimedTnt(at.x + 0.5, at.y, at.z + 0.5, 80);
        else if (!Shoot(name, stack, nozzle))
            return Eject(c, slot, nozzle);
        transfer.Take(c, slot, 1);
    }

    // The box opens away from the dispenser, or upwards when it stands on something.
    bool DispenserBehaviour::PlaceBox(const ItemStack& box, const Nozzle& nozzle) {
        const BlockPos& at = nozzle.target;
        const auto& catalog = BlockCatalog::Instance();
        const CatalogItem* item = catalog.ItemById(box.networkId);
        const auto there = blocks.Read(at);
        if (!there || !rules[*there].Is(BlockRules::Replaceable))
            return false;
        const bool stands = blocks.Read(at.Down()).value_or(BlockRegistry::kAir) != BlockRegistry::kAir;
        blocks.Write(at, catalog.PlacementBlockForItem(*item, box.meta));
        containers.Unpack(at, box, stands ? 1 : nozzle.face);
        return true;
    }

    bool DispenserBehaviour::Shoot(const std::string& item, const ItemStack& stack, const Nozzle& nozzle) {
        const int shot = item == "minecraft:arrow" && stack.meta == 0 ? projectile::Arrow
                         : item == "minecraft:snowball"               ? projectile::Snowball
                         : item == "minecraft:egg"                    ? projectile::Egg
                         : item == "minecraft:experience_bottle"      ? projectile::XpBottle
                                                                      : -1;
        if (shot < 0)
            return false;
        const auto& [dx, dy, dz] = nozzle.way;
        actors.In(nozzle.target.dimension)
            .SpawnProjectile(shot, nozzle.x, nozzle.y, nozzle.z, dx * 1.1, dy * 1.1, dz * 1.1, 0,
                             shot == projectile::Arrow);
        return true;
    }

    void DispenserBehaviour::Play(const Nozzle& nozzle, const char* sound) const {
        for (Session* s : players.In(nozzle.target.dimension))
            s->PlaySound(sound, nozzle.x, nozzle.y, nozzle.z);
    }

    // The used item makes room for another one, which is thrown when the dispenser is full.
    void DispenserBehaviour::Replace(BlockContainer& c, int slot, const Nozzle& nozzle, const char* item) {
        ItemStack returned;
        returned.networkId = BlockCatalog::Instance().ItemByName(item)->networkId;
        returned.count = 1;
        transfer.Take(c, slot, 1);
        ItemStack& free = c.slots[static_cast<size_t>(slot)];
        if (free.Empty()) {
            free = returned;
            free.stackId = containers.stackIds.Next();
        } else if (transfer.Insert(c, returned, 1, 1) == 0) {
            Throw(returned, nozzle);
        }
    }

    // Buckets work on the block in front. What they cannot fill or pour is thrown like any item.
    bool DispenserBehaviour::FillBucket(BlockContainer& c, int slot, const Nozzle& nozzle) {
        const BlockPos& at = nozzle.target;
        const uint16_t there = blocks.Read(at).value_or(BlockRegistry::kAir);
        if (waterlog::Holds(there) && blocks.ReadLiquid(at) != BlockRegistry::kAir) {
            Replace(c, slot, nozzle, "minecraft:water_bucket");
            blocks.WriteLiquid(at, BlockRegistry::kAir);
            fluids.Wake(at);
            return true;
        }
        const bool lava = there == Fluids::Block(Fluids::Kind::Lava, 0);
        if (!lava && there != Fluids::Block(Fluids::Kind::Water, 0))
            return false;
        Replace(c, slot, nozzle, lava ? "minecraft:lava_bucket" : "minecraft:water_bucket");
        blocks.Write(at, BlockRegistry::kAir);
        return true;
    }

    bool DispenserBehaviour::PourBucket(BlockContainer& c, int slot, const Nozzle& nozzle, bool lava) {
        const BlockPos& at = nozzle.target;
        const uint16_t there = blocks.Read(at).value_or(BlockRegistry::kAir);
        const bool soak = !lava && waterlog::Holds(there) && blocks.ReadLiquid(at) == BlockRegistry::kAir;
        if (there != BlockRegistry::kAir && !soak)
            return false;
        Replace(c, slot, nozzle, "minecraft:bucket");
        if (!lava && at.dimension == kNether) {
            Play(nozzle, "Fizz");
        } else if (soak) {
            blocks.WriteLiquid(at, waterlog::Water());
            fluids.Wake(at);
        } else {
            blocks.Write(at, Fluids::Block(lava ? Fluids::Kind::Lava : Fluids::Kind::Water, 0));
        }
        return true;
    }

    void DispenserBehaviour::Ignite(BlockContainer& c, int slot, const Nozzle& nozzle) {
        const BlockPos& at = nozzle.target;
        const uint16_t there = blocks.Read(at).value_or(BlockRegistry::kAir);
        if (bedrock::Blocks::Get().NameIs(there, "minecraft:tnt")) {
            blocks.Write(at, BlockRegistry::kAir);
            actors.In(at.dimension).SpawnPrimedTnt(at.x + .5, at.y, at.z + .5, 80);
        } else if (there != BlockRegistry::kAir || !(portals.Light(at) || fire.Light(at))) {
            return;
        }
        ItemStack& tool = c.slots[static_cast<size_t>(slot)];
        const int lasts = MaxDurability(tool.networkId);
        if (lasts > 0 && ++tool.damage >= lasts) {
            transfer.Take(c, slot, 1);
        } else {
            tool.stackId = containers.stackIds.Next();
            containers.MarkChanged(c);
        }
        Play(nozzle, "Ignite");
    }
}
