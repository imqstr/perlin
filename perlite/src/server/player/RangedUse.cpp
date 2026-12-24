#include "server/player/RangedUse.hpp"

#include "network/session/Session.hpp"
#include "server/level/ActorSurroundings.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/Weather.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/Equipment.hpp"
#include "server/player/PlayerList.hpp"
#include "server/player/component/Cooldowns.hpp"
#include "server/player/component/CrossbowHeld.hpp"
#include "server/player/component/ItemUse.hpp"
#include "world/actor/projectile/Fishing.hpp"
#include "world/actor/projectile/ProjectileRules.hpp"
#include "world/inventory/Durability.hpp"
#include "world/inventory/RangedWeapons.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <optional>

namespace perlin::server {
    namespace {
        // What flies when an item is thrown.
        struct Thrown {
            int type;
            double speed = 1.5;
            float raise = 0.0f; // degrees above the aim
        };

        std::optional<Thrown> ThrownBy(const std::string& item) {
            if (item == "minecraft:snowball")
                return Thrown{projectile::Snowball};
            if (item == "minecraft:egg" || item == "minecraft:blue_egg" || item == "minecraft:brown_egg")
                return Thrown{projectile::Egg};
            if (item == "minecraft:ender_pearl")
                return Thrown{projectile::EnderPearl};
            if (item == "minecraft:experience_bottle")
                return Thrown{projectile::XpBottle, 0.5, 20.0f};
            if (item == "minecraft:wind_charge")
                return Thrown{projectile::WindCharge, projectile_rules::WindPower};
            if (item == "minecraft:splash_potion")
                return Thrown{projectile::SplashPotion, 0.5, 20.0f};
            if (item == "minecraft:lingering_potion")
                return Thrown{projectile::LingeringPotion, 0.5, 20.0f};
            return std::nullopt;
        }

        // The last use before it breaks is not allowed.
        bool WornOut(const Session& who, const ItemStack& trident) {
            return !who.Creative() && trident.damage + 1 >= MaxDurability(trident.networkId);
        }
    }

    RangedUse::RangedUse(const WorldClock& clock, const Weather& weather, const PlayerList& players,
                         ActorWorlds& actors, ActorSurroundings& surroundings, Equipment& equipment)
        : clock(clock), weather(weather), players(players), actors(actors), surroundings(surroundings),
          equipment(equipment) {}

    RangedUse::Aim RangedUse::AimOf(const Session& who, float turn, float raise) {
        const double yaw = (who.Yaw() + turn) * std::numbers::pi / 180.0;
        const double pitch = (who.Pitch() - raise) * std::numbers::pi / 180.0;
        return {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    }

    bool RangedUse::Drawn(const ItemStack& item) {
        const std::string name = ItemNameOf(item.networkId);
        return name == "minecraft:bow" || name == "minecraft:crossbow" || name == "minecraft:trident";
    }

    bool RangedUse::CanDraw(Session& who) const {
        const ItemStack& held = who.Inventory().Held();
        const std::string name = ItemNameOf(held.networkId);
        if (name == "minecraft:trident")
            return !WornOut(who, held);
        const bool crossbow = name == "minecraft:crossbow";
        if (crossbow &&
            (who.Is<player::CrossbowHeld>() || clock.tick < who.Get<player::Cooldowns>().crossbow))
            return false;
        return who.Creative() || ranged::Ammo(who.Inventory(), crossbow);
    }

    void RangedUse::Draw(Session& who, const player::ItemUse& use) {
        const ItemStack& held = use.offhand ? who.Inventory().offhand : who.Inventory().MainHeld();
        if (ItemNameOf(held.networkId) == "minecraft:crossbow" && use.ticks >= ranged::ChargeTicks(held))
            LoadCrossbow(who, player::ItemUse(use), true);
    }

    void RangedUse::Release(Session& who, const player::ItemUse& use) {
        const std::string name = ItemNameOf(use.item);
        if (name == "minecraft:crossbow")
            return LoadCrossbow(who, use, false);
        who.StopUsing();
        if (name == "minecraft:bow")
            ReleaseBow(who, use.ticks);
        else
            ReleaseTrident(who, use.ticks);
    }

    void RangedUse::ReleaseBow(Session& who, int ticks) {
        const float drawn = static_cast<float>(ticks) / 20.0f;
        const float charge = std::min((drawn * drawn + drawn * 2.0f) / 3.0f, 1.0f);
        if (charge < 0.1f)
            return;
        auto& inventory = who.Inventory();
        const ItemStack bow = inventory.Held();
        ItemStack* ammo = ranged::Ammo(inventory);
        if (!who.Creative() && !ammo)
            return who.SendInventory();
        const bool endless = ammo && bow.Enchant(enchant::Infinity) > 0 && ammo->meta == 0 &&
                             ItemNameOf(ammo->networkId) == "minecraft:arrow";
        const bool pickup = !who.Creative() && !endless;
        const Aim aim = AimOf(who);
        // Aimed off a little, as every arrow of a player is.
        std::normal_distribution<double> off(0.0, 0.0075);
        const double x = aim.x + off(rng), y = aim.y + off(rng), z = aim.z + off(rng);
        const double speed = 3.0 * charge / std::max(1e-6, std::sqrt(x * x + y * y + z * z));
        Mob* arrow = actors.In(who.DimensionId())
                         .SpawnProjectile(projectile::Arrow, who.X() + aim.x * 0.5,
                                          who.Y() - 0.1 + aim.y * 0.5, who.Z() + aim.z * 0.5, x * speed,
                                          y * speed, z * speed, who.Id(), pickup, ammo);
        if (!arrow)
            return who.SendInventory();
        arrow->crit = charge >= 1.0f;
        if (const int power = bow.Enchant(enchant::Power); power > 0)
            arrow->arrowDamage += 0.5f * static_cast<float>(power) + 0.5f;
        arrow->punch = bow.Enchant(enchant::Punch);
        arrow->flame = bow.Enchant(enchant::Flame) > 0;
        if (ammo) {
            arrow->pickupItem = ammo->networkId;
            arrow->pickupMeta = ammo->meta;
        }
        if (ammo && pickup) {
            if (--ammo->count == 0)
                *ammo = {};
            if (ammo == &inventory.offhand)
                who.SendInventory();
            else
                who.SendSlot(static_cast<int>(ammo - inventory.main.data()));
        }
        equipment.DamageHeld(who, 1);
        for (Session* s : players.In(who.DimensionId()))
            s->PlaySound("Bow", who.X(), who.Y(), who.Z());
    }

    void RangedUse::LoadCrossbow(Session& who, const player::ItemUse& use, bool held) {
        auto& inventory = who.Inventory();
        const HandInUse hand(inventory, use.offhand);
        const bool ready = use.ticks >= ranged::ChargeTicks(inventory.Held()) &&
                           use.Holds(inventory.Held(), inventory.selected);
        who.StopUsing();
        const bool loaded = ready && ranged::Load(inventory, who.Creative());
        who.SendInventory();
        if (!loaded)
            return;
        who.Set<player::CrossbowHeld>(held);
        who.Get<player::Cooldowns>().crossbow = clock.tick + 2;
        who.PlaySoundTo("item.crossbow.loading.end", who.X(), who.Y(), who.Z(), 1.0f, 1.0f);
    }

    bool RangedUse::FireCrossbow(Session& who) {
        auto& inventory = who.Inventory();
        ItemStack& bow = inventory.HeldRef();
        const auto loaded = ranged::Loaded(bow);
        if (!loaded)
            return false;
        auto& ready = who.Get<player::Cooldowns>().crossbow;
        if (who.Is<player::CrossbowHeld>() || clock.tick < ready || who.Is<player::ItemUse>()) {
            who.SendHeldSlot();
            return true;
        }
        const bool rocket = ranged::IsRocket(*loaded);
        const double speed = rocket ? 1.6 : 3.15;
        int shots = 0;
        for (int i = 0; i < ranged::Shots(bow); ++i) {
            const Aim aim = AimOf(who, i == 1 ? -10.0f : i == 2 ? 10.0f : 0.0f);
            Mob* shot =
                actors.In(who.DimensionId())
                    .SpawnProjectile(rocket ? projectile::Firework : projectile::Arrow, who.X() + aim.x * 0.5,
                                     who.Y() - 0.1 + aim.y * 0.5, who.Z() + aim.z * 0.5, aim.x * speed,
                                     aim.y * speed, aim.z * speed, who.Id(),
                                     !rocket && !who.Creative() && i == 0, &*loaded);
            if (!shot)
                continue;
            ++shots;
            shot->pickupItem = loaded->networkId;
            shot->pickupMeta = loaded->meta;
            if (!rocket) {
                shot->pierceRemaining = ranged::Piercing(bow);
                shot->fixedDamage = 9.0f;
            }
        }
        if (shots == 0) {
            who.SendHeldSlot();
            return true;
        }
        ranged::StoreCharge(bow, nullptr);
        bow.stackId = inventory.NewStackId();
        equipment.DamageHeld(who, rocket ? shots * 3 : shots);
        who.SendInventory();
        ready = clock.tick + 2;
        for (Session* s : players.In(who.DimensionId()))
            s->PlaySoundTo("item.crossbow.shoot", who.X(), who.Y(), who.Z(), 1.0f, 1.0f);
        return true;
    }

    void RangedUse::ReleaseTrident(Session& who, int ticks) {
        ItemStack& held = who.Inventory().HeldRef();
        if (ticks < 10 || WornOut(who, held))
            return who.SendHeldSlot();
        const Aim aim = AimOf(who);
        if (const int riptide = std::clamp(held.Enchant(enchant::Riptide), 0, 3); riptide > 0) {
            if (!weather.WetAt(who.DimensionId(), who.X(), who.Y() - 1.5, who.Y(), who.Z()))
                return who.SendHeldSlot();
            const double speed = 1.5 + 0.5 * riptide;
            who.SetVelocity(aim.x * speed, aim.y * speed + (who.OnGround() ? 0.2 : 0.0), aim.z * speed);
            equipment.DamageHeld(who, 1);
            return;
        }
        constexpr double kSpeed = projectile_rules::TridentPower;
        Mob* shot = actors.In(who.DimensionId())
                        .SpawnProjectile(projectile::Trident, who.X() + aim.x * 0.5,
                                         who.Y() - 0.1 + aim.y * 0.5, who.Z() + aim.z * 0.5, aim.x * kSpeed,
                                         aim.y * kSpeed, aim.z * kSpeed, who.Id(), !who.Creative());
        if (!shot)
            return who.SendHeldSlot();
        auto item = std::make_shared<ItemStack>(held);
        item->count = 1;
        item->stackId = 0;
        if (!who.Creative())
            item->damage = static_cast<uint16_t>(item->damage + durability::Loss(*item, 1, false, rng));
        shot->carriedItem = std::move(item);
        shot->projectileOwner = who.StorageId();
        shot->fixedDamage = 8.0f;
        shot->loyalty = std::clamp(held.Enchant(enchant::Loyalty), 0, 3);
        shot->impaling = std::clamp(held.Enchant(enchant::Impaling), 0, 5);
        if (!who.Creative())
            held = {};
        who.SendInventory();
        for (Session* s : players.In(who.DimensionId()))
            s->PlaySoundTo("item.trident.throw", who.X(), who.Y(), who.Z(), 1.0f, 1.0f);
    }

    bool RangedUse::Throw(Session& who) {
        const ItemStack& held = who.Inventory().Held();
        if (held.Empty())
            return false;
        const std::string name = ItemNameOf(held.networkId);
        if (name == "minecraft:crossbow")
            return FireCrossbow(who);
        if (name == "minecraft:fishing_rod")
            return fishing::UseRod(surroundings, who);
        const auto thrown = ThrownBy(name);
        if (!thrown)
            return false;
        auto& cooldowns = who.Get<player::Cooldowns>();
        uint64_t* ready = thrown->type == projectile::EnderPearl   ? &cooldowns.pearl
                          : thrown->type == projectile::WindCharge ? &cooldowns.wind
                                                                   : nullptr;
        if (ready && clock.tick < *ready) {
            who.SendHeldSlot();
            return true;
        }
        const bool potion =
            thrown->type == projectile::SplashPotion || thrown->type == projectile::LingeringPotion;
        const Aim aim = AimOf(who, 0.0f, thrown->raise);
        Mob* shot = actors.In(who.DimensionId())
                        .SpawnProjectile(thrown->type, who.X() + aim.x * 0.3, who.Y() - 0.1 + aim.y * 0.3,
                                         who.Z() + aim.z * 0.3, aim.x * thrown->speed, aim.y * thrown->speed,
                                         aim.z * thrown->speed, who.Id(), false, potion ? &held : nullptr);
        if (!shot) {
            who.SendHeldSlot();
            return true;
        }
        if (potion)
            shot->pickupMeta = held.meta;
        if (ready) {
            const bool wind = thrown->type == projectile::WindCharge;
            proto::ClientStartItemCooldownPacket cooldown;
            cooldown.category = wind ? "wind_charge" : "ender_pearl";
            cooldown.duration = wind ? 10 : 20;
            *ready = clock.tick + static_cast<uint64_t>(cooldown.duration);
            who.Send(cooldown);
        }
        for (Session* s : players.In(who.DimensionId()))
            s->PlaySound("Throw", who.X(), who.Y(), who.Z());
        if (!who.Creative()) {
            who.Inventory().TakeHeld(1);
            who.SendHeldSlot();
        }
        who.NoteActive();
        return true;
    }
}
