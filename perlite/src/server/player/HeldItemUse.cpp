#include "server/player/HeldItemUse.hpp"

#include "network/session/Session.hpp"
#include "plugin/PluginEvents.hpp"
#include "server/level/DroppedItems.hpp"
#include "server/player/Equipment.hpp"
#include "server/player/Foods.hpp"
#include "server/player/PlayerEffects.hpp"
#include "server/player/PlayerList.hpp"
#include "server/player/RangedUse.hpp"
#include "server/player/component/AttributesChanged.hpp"
#include "server/player/component/CrossbowHeld.hpp"
#include "server/player/component/Food.hpp"
#include "server/player/component/ItemUse.hpp"
#include "server/player/component/LookChanged.hpp"
#include "world/actor/projectile/PotionEffects.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server {
    namespace {
        namespace effect = player::effect;

        constexpr int kEatEvent = 57;

        const ItemStack& UsedHand(const Session& who, const player::ItemUse& use) {
            return use.offhand ? who.Inventory().offhand : who.Inventory().MainHeld();
        }

        bool StillHolds(const Session& who, const player::ItemUse& use) {
            return use.Holds(UsedHand(who, use), who.Inventory().selected);
        }
    }

    HeldItemUse::HeldItemUse(const BlockWorld& blocks, const PlayerList& players, DroppedItems& items,
                             PluginEvents& events, PlayerEffects& effects, RangedUse& ranged)
        : blocks(blocks), players(players), items(items), events(events), effects(effects), ranged(ranged) {}

    void HeldItemUse::Start(Session& who) {
        if (who.Is<player::ItemUse>())
            return;
        const ItemStack& held = who.Inventory().Held();
        if (held.Empty())
            return;
        if (RangedUse::Drawn(held)) {
            if (!ranged.CanDraw(who))
                return;
        } else {
            const auto food = FoodOf(ItemNameOf(held.networkId));
            if (!food || (!food->always && who.Food() >= player::Food::kFull && !who.Creative()))
                return;
        }
        who.Put(player::ItemUse(held, who.Inventory().selected, who.Inventory().offActive));
        who.Put<player::LookChanged>();
    }

    void HeldItemUse::Tick(Session& who) {
        auto& use = who.Get<player::ItemUse>();
        if (!StillHolds(who, use))
            return who.StopUsing();
        use.ticks++;
        const ItemStack& held = UsedHand(who, use);
        if (RangedUse::Drawn(held))
            return ranged.Draw(who, use);
        const auto food = FoodOf(ItemNameOf(use.item));
        if (!food)
            return;
        if (use.ticks >= food->ticks)
            return Finish(who);
        if (use.ticks % 4 == 0 && food->nutrition > 0)
            for (Session* s : players.In(who.DimensionId()))
                if (s != &who)
                    s->MobEvent(who.Id(), kEatEvent, static_cast<int>(use.item) << 16);
    }

    void HeldItemUse::Release(Session& who, bool consumed) {
        who.LowerShield();
        who.Drop<player::CrossbowHeld>();
        if (!who.Is<player::ItemUse>())
            return;
        const player::ItemUse use = who.Get<player::ItemUse>();
        const HandInUse hand(who.Inventory(), use.offhand);
        if (!StillHolds(who, use)) {
            who.StopUsing();
            who.SendHeldSlot();
            return;
        }
        if (RangedUse::Drawn(who.Inventory().Held()))
            return ranged.Release(who, use);
        const auto food = FoodOf(ItemNameOf(use.item));
        // The client may be a few ticks ahead.
        if (consumed && food && use.ticks >= food->ticks - 6)
            Finish(who);
        else
            who.StopUsing();
    }

    void HeldItemUse::Finish(Session& who) {
        const player::ItemUse use = who.Get<player::ItemUse>();
        auto& inventory = who.Inventory();
        const HandInUse hand(inventory, use.offhand);
        who.StopUsing();
        const std::string name = ItemNameOf(use.item);
        const auto food = FoodOf(name);
        if (!food)
            return;
        if (events.ItemConsume(who, name)) {
            who.SendInventory();
            who.SendAttributes();
            return;
        }
        if (!who.Creative()) {
            auto& stomach = who.Get<player::Food>();
            stomach.level = std::min(player::Food::kFull, stomach.level + food->nutrition);
            stomach.saturation =
                std::min(static_cast<float>(stomach.level), stomach.saturation + food->saturation);
        }
        Digest(who, name.substr(name.find(':') + 1), use.meta);
        if (!who.Creative()) {
            inventory.TakeHeld(1);
            if (food->leftover)
                LeaveRest(who, food->leftover);
            who.SendInventory();
        }
        for (Session* s : players.In(who.DimensionId())) {
            s->MobEvent(who.Id(), kEatEvent,
                        static_cast<int>(static_cast<uint32_t>(static_cast<uint16_t>(use.item)) << 16));
            s->PlaySound("Burp", who.X(), who.Y(), who.Z());
        }
        who.Put<player::AttributesChanged>();
    }

    void HeldItemUse::LeaveRest(Session& who, const char* item) {
        const CatalogItem* rest = BlockCatalog::Instance().ItemByName(item);
        if (!rest)
            return;
        auto& inventory = who.Inventory();
        if (inventory.Held().Empty())
            inventory.HeldRef() = inventory.MakeStack(rest->networkId, 1);
        else if (inventory.Give(rest->networkId, 1) > 0)
            items.SpawnFrom(who, {.networkId = rest->networkId, .count = 1});
    }

    void HeldItemUse::Digest(Session& who, const std::string& food, uint16_t potion) {
        const auto chance = [&](float share) {
            return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) < share;
        };
        const auto give = [&](int id, int amplifier, int ticks) {
            effects.Add(who, id, amplifier, ticks);
        };
        if (food == "potion") {
            for (const auto& e : potions::kEffects)
                if (e.meta == potion)
                    give(e.id, e.amplifier, e.ticks);
        } else if (food == "golden_apple") {
            give(effect::Regeneration, 1, 100);
            give(effect::Absorption, 0, 2400);
        } else if (food == "enchanted_golden_apple" || food == "appleEnchanted") {
            give(effect::Regeneration, 1, 600);
            give(effect::Absorption, 3, 2400);
            give(effect::Resistance, 0, 6000);
            give(effect::FireResistance, 0, 6000);
        } else if ((food == "chicken" && chance(0.3f)) || (food == "rotten_flesh" && chance(0.8f))) {
            give(effect::Hunger, 0, 600);
        } else if ((food == "poisonous_potato" && chance(0.6f)) || food == "spider_eye") {
            give(effect::Poison, 0, 100);
        } else if (food == "pufferfish") {
            give(effect::Hunger, 2, 300);
            give(effect::Nausea, 0, 300);
            give(effect::Poison, 3, 1200);
        } else if (food == "honey_bottle") {
            effects.Remove(who, effect::Poison);
        } else if (food == "milk_bucket") {
            effects.Clear(who);
        } else if (food == "chorus_fruit") {
            TeleportNearby(who);
        }
    }

    void HeldItemUse::TeleportNearby(Session& who) {
        std::uniform_real_distribution<double> aside(-8, 8);
        const auto solid = [&](const BlockPos& at) {
            const auto block = blocks.Read(at);
            return block && BlockSolid(*block);
        };
        for (int attempt = 0; attempt < 16; attempt++) {
            BlockPos at = BlockPos::Containing(who.DimensionId(), who.X() + aside(rng),
                                               who.Y() - Session::kEyeHeight, who.Z() + aside(rng));
            at.y += 8;
            for (int tried = 0; tried <= 16; tried++, at.y--) {
                if (!solid(at.Down()) || solid(at) || solid(at.Up()))
                    continue;
                who.Teleport(at.x + 0.5, at.y + Session::kEyeHeight, at.z + 0.5);
                return;
            }
        }
    }
}
