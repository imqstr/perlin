#include "test_util.hpp"
#include "world/inventory/RangedWeapons.hpp"
#include "world/actor/projectile/PotionEffects.hpp"
#include "world/actor/projectile/ProjectileRules.hpp"
#include "world/actor/projectile/ProjectileKinds.hpp"
#include "world/actor/storage/TridentStorage.hpp"
#include "world/actor/projectile/FireworkRules.hpp"
#include "world/actor/projectile/WeatherRules.hpp"
#include "world/actor/component/Components.hpp"
#include <cmath>

using namespace perlin::server;
namespace nbt = perlin::nbt;
int main(int argc, char** argv) {
    if (argc != 2)
        return 1;
    const std::string data = argv[1];
    auto& catalog = BlockCatalog::Instance();
    std::string err;
    if (!catalog.Load(data + "/blocks/block_states.json", data + "/blocks/block_destroy.tsv", err,
                      data + "/items/extra_items.txt")) {
        std::fprintf(stderr, "catalog: %s\n", err.c_str());
        return 1;
    }
    const auto* crossbow = catalog.ItemByName("minecraft:crossbow");
    const auto* arrow = catalog.ItemByName("minecraft:arrow");
    if (!crossbow || !arrow)
        return 1;
    PlayerInventory inv;
    inv.main[0] = inv.MakeStack(crossbow->networkId, 1);
    inv.main[1] = inv.MakeStack(arrow->networkId, 5);
    inv.offhand = inv.MakeStack(arrow->networkId, 2);
    inv.offhand.meta = 26;
    auto& bow = inv.main[0];
    auto tag = nbt::Value::Make(nbt::Compound);
    tag.SetString("CustomData", "keep");
    nbt::Write(tag, nbt::Encoding::LittleEndian, bow.extraNbt);
    bow.name = "Named Crossbow";
    bow.damage = 5;
    CHECK(ranged::ChargeTicks(bow) == 25);
    CHECK(ranged::Ammo(inv) == &inv.offhand);
    const auto old = bow.stackId;
    CHECK(ranged::Load(inv, false));
    CHECK(bow.stackId != old && inv.offhand.count == 1 && inv.main[1].count == 5);
    CHECK(!ranged::Load(inv, false));
    CHECK(inv.offhand.count == 1);
    auto loaded = ranged::Loaded(bow);
    CHECK(loaded && loaded->meta == 26 && loaded->count == 1 && loaded->networkId == arrow->networkId);
    // Save/reload actual Bedrock item NBT; charged ammo is not a per-session flag.
    auto serialized = ItemToNbt(bow, 0);
    std::vector<uint8_t> bytes;
    nbt::Write(serialized, nbt::Encoding::LittleEndian, bytes);
    nbt::Value restored;
    CHECK(nbt::Read(bytes, nbt::Encoding::LittleEndian, restored));
    ItemStack copy;
    CHECK(ItemFromNbt(restored, &inv, copy));
    CHECK(copy.Same(bow));
    CHECK(ranged::Loaded(copy) && ranged::Loaded(copy)->meta == 26);
    ranged::StoreCharge(copy, nullptr);
    CHECK(!ranged::Loaded(copy));
    CHECK(ranged::Residual(copy).String("CustomData") == "keep");
    CHECK(copy.damage == 5 && copy.name == "Named Crossbow");
    bow.enchants = {{35, 3}, {33, 1}, {34, 4}};
    CHECK(ranged::ChargeTicks(bow) == 10 && ranged::Shots(bow) == 3 && ranged::Piercing(bow) == 0);
    bow.enchants = {{35, 1}, {34, 4}};
    CHECK(ranged::ChargeTicks(bow) == 20 && ranged::Shots(bow) == 1 && ranged::Piercing(bow) == 4);
    PlayerInventory noAmmo;
    noAmmo.main[0] = noAmmo.MakeStack(crossbow->networkId, 1);
    CHECK(!ranged::Load(noAmmo, false));
    CHECK(ranged::Load(noAmmo, true));
    CHECK(ranged::Loaded(noAmmo.Held()) && ranged::Loaded(noAmmo.Held())->meta == 0);
    PlayerInventory off;
    off.offActive = true;
    off.offhand = off.MakeStack(crossbow->networkId, 1);
    off.main[0] = off.MakeStack(arrow->networkId, 1);
    off.main[0].meta = 15;
    CHECK(ranged::Load(off, false));
    CHECK(off.main[0].Empty() && ranged::Loaded(off.offhand) && ranged::Loaded(off.offhand)->meta == 15);
    // Rockets are valid crossbow ammunition, never ordinary bow ammunition.
    const auto* rocket = catalog.ItemByName("minecraft:firework_rocket");
    if (!rocket)
        rocket = catalog.ItemByName("minecraft:fireworks");
    CHECK(rocket != nullptr);
    if (rocket) {
        PlayerInventory rockets;
        rockets.main[0] = rockets.MakeStack(crossbow->networkId, 1);
        rockets.main[1] = rockets.MakeStack(arrow->networkId, 5);
        rockets.offhand = rockets.MakeStack(rocket->networkId, 3);
        auto firework = nbt::Value::Make(nbt::Compound);
        auto explosions = nbt::Value::Make(nbt::List);
        explosions.listType = nbt::Compound;
        for (int i = 0; i < 2; ++i)
            explosions.list.push_back(nbt::Value::Make(nbt::Compound));
        firework.SetByte("Flight", 3);
        firework.Set("Explosions", std::move(explosions));
        auto root = nbt::Value::Make(nbt::Compound);
        root.Set("Fireworks", std::move(firework));
        nbt::Write(root, nbt::Encoding::LittleEndian, rockets.offhand.extraNbt);
        rockets.offhand.name = "Test rocket";
        CHECK(ranged::Ammo(rockets) == &rockets.main[1]);
        CHECK(ranged::Ammo(rockets, true) == &rockets.offhand);
        CHECK(ranged::Load(rockets, false));
        CHECK(!ranged::Load(rockets, false));
        CHECK(rockets.offhand.count == 2 && rockets.main[1].count == 5);
        auto charged = ranged::Loaded(rockets.Held());
        CHECK(charged && charged->count == 1 && charged->name == "Test rocket");
        if (charged) {
            auto spec = fireworks::Read(*charged);
            CHECK(spec.flight == 3 && spec.stars == 2);
            CHECK(fireworks::Lifetime(spec, 5, 6) == 51);
            CHECK(fireworks::Damage(spec, 0) == 9 && fireworks::Damage(spec, 5) == 0);
        }
        ItemStack emptyRocket;
        CHECK(fireworks::Damage(fireworks::Read(emptyRocket), 0) == 0);
        auto savedBow = ItemToNbt(rockets.Held(), 0);
        ItemStack reload;
        CHECK(ItemFromNbt(savedBow, &rockets, reload));
        auto recovered = ranged::Loaded(reload);
        CHECK(recovered && charged && recovered->Same(*charged));
    }
    CHECK(weather::RainBiome(1, 64));
    CHECK(!weather::RainBiome(2, 64) && !weather::RainBiome(35, 64));
    CHECK(!weather::RainBiome(12, 64) && !weather::RainBiome(178, 64));
    CHECK(weather::RainBiome(5, 64) && !weather::RainBiome(5, 250));
    CHECK(weather::OpenSky(64, 319, [](int) {
        return false;
    }));
    CHECK(!weather::OpenSky(64, 319, [](int y) {
        return y == 80;
    }));
    CHECK(potions::CloudWait == 20 && potions::CloudDuration == 600 && potions::CloudReapply == 40);
    CHECK(potions::Harmful(7) && potions::Harmful(19) && !potions::Harmful(6));
    CHECK(projectile_rules::WindBurstVelocity(0) == 0 &&
          projectile_rules::WindBurstVelocity(3) > projectile_rules::WindBurstVelocity(1));
    CHECK(potions::ArrowPotion(0) == -1 && potions::ArrowPotion(6) == 5 && potions::ArrowPotion(47) == 46 &&
          potions::ArrowPotion(65535) == -1);
    CHECK(potions::Duration({25, 19, 0, 900}, 0.125) == 112);
    CHECK(potions::Duration({21, 6, 0, 1}, 0.125) == 1);
    CHECK(potions::Duration({21, 6, 0, 1}, 0) == 0);
    using namespace projectile_rules;
    CHECK(TridentDamage(8, 5, true) == 20.5f && TridentDamage(8, 5, false) == 8.0f);
    auto impulse = WindImpulse(0, 1, 0, 1, 0);
    CHECK(impulse[1] > 0 && impulse[0] == 0 && impulse[2] == 0);
    CHECK(WindImpulse(0, 3, 0, 1, 0)[1] == 0 && WindImpulse(0, 1, 0, 0, 0)[1] == 0 &&
          WindImpulse(0, 1, 0, 1, 1)[1] == 0);
    CHECK(std::abs(ProtectedDescent(70, 65, 64)) < 1e-9);
    CHECK(std::abs(ProtectedDescent(65, 60, 64) - 4) < 1e-9);
    CHECK(std::abs(ProtectedDescent(60, 58, 64) - 2) < 1e-9);
    const auto* trident = catalog.ItemByName("minecraft:trident");
    CHECK(trident != nullptr);
    if (trident) {
        ItemStack stack = inv.MakeStack(trident->networkId, 1);
        stack.damage = 16;
        stack.name = "Named Trident";
        stack.enchants = {{31, 3}, {29, 4}};
        stack.extraNbt = bow.extraNbt;
        const actor::SavedTrident thrown{.position = {31.25, 64, -9.25},
                                         .velocity = {0, .1, 0},
                                         .account = "account_test",
                                         .stack = stack,
                                         .age = 40,
                                         .returning = true,
                                         .spent = true};
        entt::registry world;
        const auto make = [&](const actor::SavedTrident& state) {
            const entt::handle actor(world, world.create());
            actor.emplace<actor::ActorId>(uint64_t{5000032});
            actor.emplace<actor::Position>(state.position);
            actor.emplace<actor::Velocity>();
            actor.emplace<actor::Rotation>();
            actor.emplace<actor::Age>();
            actor::describeProjectile(actor, actor::ProjectileType::Trident);
            actor::restoreTrident(actor, state);
            return actor;
        };
        const auto original = make(thrown);
        CHECK(actor::savesTrident(original));
        std::vector<uint8_t> saved;
        nbt::Write(actor::saveTrident(original), nbt::Encoding::LittleEndian, saved);
        nbt::Value parsed;
        CHECK(nbt::Read(saved, nbt::Encoding::LittleEndian, parsed));
        CHECK(parsed.Int("UniqueId") == 5000032);
        const auto record = actor::readTrident(parsed);
        CHECK(record);
        if (record) {
            const auto restored = make(*record);
            const auto& state = restored.get<actor::Trident>();
            const auto& shooter = restored.get<actor::Shooter>();
            CHECK(restored.get<actor::Recoverable>().stack.Same(stack));
            CHECK(shooter.id == 0 && shooter.account == thrown.account);
            CHECK(state.loyalty == 3 && state.impaling == 4 && state.returning && state.spent);
            CHECK(restored.get<actor::Position>().x == 31.25 && restored.get<actor::Velocity>().y == .1 &&
                  restored.get<actor::Age>().ticks == 40);
        }
        parsed.Set("Item", ItemToNbt(inv.main[1], 0));
        CHECK(!actor::readTrident(parsed));
        original.remove<actor::Recoverable>();
        CHECK(!actor::savesTrident(original));
    }
    std::printf("Ranged item persistence, charge, ammo, impact rules: %d failures\n", g_failed);
    return g_failed ? 1 : 0;
}
