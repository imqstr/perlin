#include "server/blocks/Buckets.hpp"

#include "network/session/Session.hpp"
#include "server/blocks/Fluids.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/DroppedItems.hpp"
#include "server/player/PlayerList.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/block/Waterlog.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace perlin::server {
    namespace {
        using Kind = Fluids::Kind;

        // The mob in a bucket of fish, or an empty name.
        std::string MobIn(const std::string& bucket) {
            static constexpr const char* kMobs[] = {"minecraft:cod",          "minecraft:salmon",
                                                    "minecraft:pufferfish",   "minecraft:tropical_fish",
                                                    "minecraft:tropicalfish", "minecraft:axolotl",
                                                    "minecraft:tadpole"};
            const auto mob = std::ranges::find_if(kMobs, [&](const std::string& name) {
                return bucket == name + "_bucket";
            });
            if (mob == std::end(kMobs))
                return {};
            return std::string(*mob) == "minecraft:tropical_fish" ? "minecraft:tropicalfish" : *mob;
        }
    }

    Buckets::Buckets(LevelBlocks& blocks, const BlockRuleTable& table, Fluids& fluids,
                     const PlayerList& players, ActorWorlds& actors, DroppedItems& items)
        : blocks(blocks), table(table), fluids(fluids), players(players), actors(actors), items(items) {}

    void Buckets::Exchange(Session& by, const char* item) {
        const CatalogItem* next = BlockCatalog::Instance().ItemByName(item);
        if (by.Creative() || !next)
            return;
        PlayerInventory& inventory = by.Inventory();
        ItemStack& held = inventory.HeldRef();
        if (held.count <= 1) {
            held = inventory.MakeStack(next->networkId, 1);
        } else {
            held.count--;
            if (inventory.Give(next->networkId, 1) > 0)
                items.SpawnFrom(by, inventory.MakeStack(next->networkId, 1));
        }
        by.SendInventory();
    }

    void Buckets::Play(const BlockPos& at, const char* sound) const {
        for (Session* s : players.In(at.dimension))
            s->PlaySound(sound, at.x + 0.5, at.y + 0.5, at.z + 0.5);
    }

    bool Buckets::Scoop(Session& by, const BlockPos& at) {
        const uint16_t block = blocks.Read(at).value_or(BlockRegistry::kAir);
        const BlockRules& there = table[block];
        const bool lava = there.fluid == Kind::Lava;
        if (there.fluid != Kind::None && there.fluidDepth == 0) {
            blocks.Write(at, BlockRegistry::kAir);
        } else if (waterlog::Holds(block) && blocks.ReadLiquid(at) != BlockRegistry::kAir) {
            blocks.WriteLiquid(at, BlockRegistry::kAir);
            fluids.Wake(at);
        } else {
            return false;
        }
        Play(at, lava ? "BucketFillLava" : "BucketFillWater");
        Exchange(by, lava ? "minecraft:lava_bucket" : "minecraft:water_bucket");
        return true;
    }

    bool Buckets::Fill(Session& by) {
        if (by.GameMode() == 2)
            return false;
        const double yaw = by.Yaw() * std::numbers::pi / 180.0, pitch = by.Pitch() * std::numbers::pi / 180.0;
        const double dx = -std::sin(yaw) * std::cos(pitch), dy = -std::sin(pitch),
                     dz = std::cos(yaw) * std::cos(pitch);
        for (double t = 0.0; t <= 5.5; t += 0.05) {
            const auto at =
                BlockPos::Containing(by.DimensionId(), by.X() + dx * t, by.Y() + dy * t, by.Z() + dz * t);
            const auto block = blocks.Read(at);
            if (!block)
                return false;
            if (Scoop(by, at))
                return true;
            if (table[*block].fluid == Kind::None && BlockSolid(*block))
                return false;
        }
        return false;
    }

    bool Buckets::Pour(Session& by, const std::string& bucket, const BlockPos& at, int face) {
        const bool lava = bucket == "minecraft:lava_bucket";
        const std::string mob = MobIn(bucket);
        const auto target = blocks.Read(at);
        if (!target || (!lava && mob.empty() && bucket != "minecraft:water_bucket"))
            return false;
        const bool boils = !lava && at.dimension == kNether;
        if (!lava && !boils && mob.empty() && waterlog::Holds(*target) &&
            blocks.ReadLiquid(at) == BlockRegistry::kAir) {
            blocks.WriteLiquid(at, waterlog::Water());
            fluids.Wake(at);
            Exchange(by, "minecraft:bucket");
            return true;
        }
        const BlockPos spot = at.Beside(face);
        const auto there = blocks.Read(spot);
        if (!there || !by.InReach(spot.x, spot.y, spot.z) ||
            (table[*there].fluid == Kind::None && !table[*there].Is(BlockRules::Washable)))
            return false;
        // The mob first: when it cannot appear, the bucket keeps it.
        if (!mob.empty() &&
            !actors.In(at.dimension).Spawn().mob(mob, spot.x + 0.5, spot.y, spot.z + 0.5, true))
            return false;
        if (boils) {
            Play(spot, "Fizz");
        } else {
            blocks.Write(spot, Fluids::Block(lava ? Kind::Lava : Kind::Water, 0));
            Play(spot, lava ? "BucketEmptyLava" : "BucketEmptyWater");
        }
        Exchange(by, "minecraft:bucket");
        return true;
    }
}
