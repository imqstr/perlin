#include "world/actor/projectile/ProjectileKinds.hpp"

#include "world/actor/component/Components.hpp"
#include "world/actor/mob/MobDef.hpp"
#include "world/actor/projectile/Flight.hpp"
#include "world/actor/projectile/ProjectileRules.hpp"

#include <map>

namespace perlin::server::actor {
    namespace {
        MobDef named(const char* id, float width = 0.25f, float height = 0.25f) {
            MobDef def;
            def.id = id;
            def.width = width;
            def.height = height;
            def.health = 1;
            def.speed = 0;
            return def;
        }

        struct Kind {
            MobDef def;
            Flight flight;
        };

        const Kind& kindOf(ProjectileType type) {
            using enum ProjectileType;
            static const std::map<ProjectileType, Kind> kinds{
                {Arrow, {named("minecraft:arrow"), {.gravity = 0.05}}},
                {Snowball, {named("minecraft:snowball"), {.snowDamage = 3}}},
                {Egg, {named("minecraft:egg"), {}}},
                {EnderPearl, {named("minecraft:ender_pearl"), {.gravity = 0.025, .drag = 1, .waterDrag = 1}}},
                {XpBottle, {named("minecraft:xp_bottle"), {.gravity = 0.05}}},
                {DragonFireball,
                 {named("minecraft:dragon_fireball", 1, 1),
                  {.gravity = 0,
                   .drag = 1,
                   .waterDrag = 1,
                   .push = 0,
                   .meetsCrystals = false,
                   .sparesShooter = true}}},
                {FishingHook, {named("minecraft:fishing_hook"), {}}},
                {Trident,
                 {named("minecraft:thrown_trident", 0.25f, 0.35f),
                  {.gravity = projectile_rules::TridentGravity, .waterDrag = 0.99, .sparesShooter = true}}},
                {WindCharge,
                 {named("minecraft:wind_charge_projectile", 0.3125f, 0.3125f),
                  {.gravity = 0,
                   .drag = projectile_rules::WindLiquidInertia,
                   .waterDrag = projectile_rules::WindLiquidInertia,
                   .shoves = false,
                   .meetsCrystals = false}}},
                {SplashPotion, {named("minecraft:splash_potion"), {.gravity = 0.05, .shoves = false}}},
                {LingeringPotion, {named("minecraft:lingering_potion"), {.gravity = 0.05, .shoves = false}}},
                {Firework,
                 {named("minecraft:fireworks_rocket"),
                  {.gravity = 0, .drag = 1, .waterDrag = 1, .meetsBodies = false}}}};
            return kinds.at(type);
        }
    }

    const MobDef& projectileDef(ProjectileType type) {
        return kindOf(type).def;
    }

    void describeProjectile(entt::handle projectile, ProjectileType type) {
        if (type == ProjectileType::FishingHook) {
            projectile.emplace<actor::FishingHook>();
            return;
        }
        projectile.emplace<Projectile>(kindOf(type).flight);
        switch (type) {
        case ProjectileType::Arrow:
            projectile.emplace<ImpactDamage>();
            projectile.emplace<Potion>();
            break;
        case ProjectileType::Trident:
            projectile.emplace<ImpactDamage>();
            projectile.emplace<actor::Trident>();
            break;
        case ProjectileType::Egg:
            projectile.emplace<HatchesChicks>();
            break;
        case ProjectileType::EnderPearl:
            projectile.emplace<TeleportsShooter>();
            break;
        case ProjectileType::XpBottle:
            projectile.emplace<DropsExperience>();
            break;
        case ProjectileType::DragonFireball:
            projectile.emplace<LeavesBreath>();
            break;
        case ProjectileType::WindCharge:
            projectile.emplace<BurstsWind>();
            break;
        case ProjectileType::SplashPotion:
            projectile.emplace<Potion>();
            projectile.emplace<SplashesPotion>();
            break;
        case ProjectileType::LingeringPotion:
            projectile.emplace<Potion>();
            projectile.emplace<LeavesPotionCloud>();
            break;
        case ProjectileType::Firework:
            projectile.emplace<actor::Firework>();
            break;
        default:
            break;
        }
    }
}
