#include "client/systems/actor/system/shared/MobStateSystem.hpp"

#include <algorithm>

namespace perlin::entity {
    void tickMobStates(Query<ReadWrite<AttackAnimation>> attacks, Query<ReadWrite<OfferFlower>> flowers,
                       Query<ReadWrite<ShulkerShell>> shells, Query<ReadWrite<WitherState>> withers,
                       Query<ReadWrite<WardenSenses>> wardens) {
        for (const auto [actor, attack] : attacks.each()) {
            attack.attackTicks = std::max(attack.attackTicks - 1, 0);
        }
        for (const auto [actor, flower] : flowers.each()) {
            flower.offerFlowerTicks = std::max(flower.offerFlowerTicks - 1, 0);
        }
        for (const auto [actor, shell] : shells.each()) {
            constexpr float step = 0.05f;
            const float target = static_cast<float>(shell.peekTarget) * 0.01f;
            shell.prevPeek = shell.peek;
            shell.peek += std::clamp(target - shell.peek, -step, step);
        }
        for (const auto [actor, wither] : withers.each()) {
            if (wither.invulnerableTicks > 0) {
                wither.spawnOverlay = std::max(wither.spawnOverlay - 0.0075f, 0.0f);
            }
        }
        for (const auto [actor, warden] : wardens.each()) {
            if (++warden.beatTicks > warden.beatLength) {
                warden.beatLength = warden.heartbeatInterval;
                warden.beatTicks = 0;
            }
            if (warden.vibrationTicks >= 0) {
                ++warden.vibrationTicks;
            }
        }
    }
}
