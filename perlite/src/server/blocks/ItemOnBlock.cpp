#include "server/blocks/ItemOnBlock.hpp"

#include "network/session/Session.hpp"
#include "server/blocks/Buckets.hpp"
#include "server/blocks/Fire.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/Portals.hpp"
#include "server/player/PlayerList.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/end/DragonFight.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>

namespace perlin::server {
    namespace {
        void TakeOne(Session& by) {
            if (by.Creative())
                return;
            by.Inventory().TakeHeld(1);
            by.SendHeldSlot();
        }
    }

    ItemOnBlock::ItemOnBlock(LevelBlocks& blocks, Buckets& buckets, Fire& fire, Portals& portals,
                             DragonFight& fight, ActorWorlds& actors, const PlayerList& players)
        : blocks(blocks), buckets(buckets), fire(fire), portals(portals), fight(fight), actors(actors),
          players(players) {}

    bool ItemOnBlock::Use(Session& by, const BlockPos& at, int face, const CatalogItem& item) {
        const std::string& n = item.name;
        if (n == "minecraft:bucket")
            return buckets.Fill(by);
        if (n.ends_with("_bucket"))
            return buckets.Pour(by, n, at, face);
        if (n == "minecraft:flint_and_steel" || n == "minecraft:fire_charge")
            return Ignite(by, at, face, n == "minecraft:fire_charge");
        if (n.ends_with("_spawn_egg"))
            return Hatch(by, at, face, n);
        if (n.ends_with("_shulker_box"))
            return WashBox(by, at, item);
        if (n == "minecraft:end_crystal")
            return fight.UseEndCrystal(by, at.x, at.y, at.z);
        return n == "minecraft:ender_eye" && SetEye(by, at);
    }

    bool ItemOnBlock::Ignite(Session& by, const BlockPos& at, int face, bool charge) {
        if (bedrock::Blocks::Get().NameIs(blocks.Read(at).value_or(BlockRegistry::kAir), "minecraft:tnt")) {
            if (!actors.In(at.dimension).Spawn().tnt(at.x + 0.5, at.y, at.z + 0.5, 80))
                return false;
            blocks.Write(at, BlockRegistry::kAir);
        } else {
            const BlockPos spot = at.Beside(face);
            if (!portals.Light(spot) && !fire.Light(spot))
                return false;
            for (Session* s : players.In(at.dimension))
                s->PlaySound("Ignite", spot.x + 0.5, spot.y + 0.5, spot.z + 0.5);
        }
        if (charge) {
            TakeOne(by);
        } else if (!by.Creative()) {
            by.DamageHeld(1);
            by.SendHeldSlot();
        }
        return true;
    }

    bool ItemOnBlock::Hatch(Session& by, const BlockPos& at, int face, const std::string& egg) {
        const std::string mob = egg.substr(0, egg.size() - std::string_view("_spawn_egg").size());
        const BlockPos spot = at.Beside(face);
        const auto there = blocks.Read(spot);
        if (!MobRegistry::Instance().Find(mob) || !there || BlockSolid(*there) ||
            !by.InReach(spot.x, spot.y, spot.z) ||
            !actors.In(at.dimension).Spawn().mob(mob, spot.x + 0.5, spot.y, spot.z + 0.5, true))
            return false;
        TakeOne(by);
        return true;
    }

    bool ItemOnBlock::WashBox(Session& by, const BlockPos& at, const CatalogItem& box) {
        constexpr int kLevel = 2; // of the six steps of a full cauldron
        const auto& all = bedrock::Blocks::Get();
        const uint16_t cauldron = blocks.Read(at).value_or(BlockRegistry::kAir);
        const CatalogItem* plain = BlockCatalog::Instance().ItemByName("minecraft:undyed_shulker_box");
        const std::string* liquid = all.Text(cauldron, "cauldron_liquid");
        const int water = all.Int(cauldron, "fill_level").value_or(0);
        if (!plain || plain->networkId == box.networkId || !liquid || *liquid != "water" || water == 0)
            return false;
        blocks.Write(at, all.With(cauldron, "fill_level", std::max(0, water - kLevel)));
        ItemStack& held = by.Inventory().HeldRef();
        held = held.As(plain->networkId);
        held.stackId = by.Inventory().NewStackId();
        by.SendHeldSlot();
        for (Session* s : players.In(at.dimension))
            s->SendLevelEvent(3503, at.x + 0.5, at.y + 0.5, at.z + 0.5);
        return true;
    }

    bool ItemOnBlock::HasEye(const BlockPos& at) const {
        const uint16_t block = blocks.Read(at).value_or(BlockRegistry::kAir);
        return bedrock::Blocks::Get().Flag(block, "end_portal_eye_bit");
    }

    bool ItemOnBlock::SetEye(Session& by, const BlockPos& at) {
        const auto& all = bedrock::Blocks::Get();
        const uint16_t frame = blocks.Read(at).value_or(BlockRegistry::kAir);
        if (!all.NameIs(frame, "minecraft:end_portal_frame") || HasEye(at))
            return false;
        blocks.Write(at, all.With(frame, "end_portal_eye_bit", true));
        TakeOne(by);
        OpenEndPortal(at);
        return true;
    }

    // The portal opens when the twelve frames around it have their eyes.
    void ItemOnBlock::OpenEndPortal(const BlockPos& frame) {
        const auto complete = [this](const BlockPos& centre) {
            for (int k = -1; k <= 1; k++)
                if (!HasEye(centre.Offset(k, 0, -2)) || !HasEye(centre.Offset(k, 0, 2)) ||
                    !HasEye(centre.Offset(-2, 0, k)) || !HasEye(centre.Offset(2, 0, k)))
                    return false;
            return true;
        };
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++) {
                const BlockPos centre = frame.Offset(dx, 0, dz);
                if (!complete(centre))
                    continue;
                const uint16_t portal = BlockCatalog::Instance().DefaultBlock("end_portal");
                for (int px = -1; px <= 1; px++)
                    for (int pz = -1; pz <= 1; pz++)
                        blocks.Write(centre.Offset(px, 0, pz), portal);
                return;
            }
    }
}
