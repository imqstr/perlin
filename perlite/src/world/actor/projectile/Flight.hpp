#pragma once
#include "world/actor/component/Firework.hpp"
#include "world/actor/component/FishingHook.hpp"
#include "world/actor/component/Trident.hpp"

#include <cstdint>

namespace perlin::server::actor {
    enum class ProjectileType : uint8_t {
        Arrow,
        Snowball,
        Egg,
        EnderPearl,
        XpBottle,
        DragonFireball,
        FishingHook,
        Trident,
        WindCharge,
        SplashPotion,
        LingeringPotion,
        Firework
    };

    // How a projectile flies and what it does to a body it meets.
    struct Flight {
        double gravity = 0.03, drag = 0.99, waterDrag = 0.6;
        double push = 0.4;
        float snowDamage = 0;
        bool shoves = true;
        bool meetsBodies = true, meetsCrystals = true, sparesShooter = false;
    };
}
