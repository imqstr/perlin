#include "world/actor/combat/Potions.hpp"

#include "network/session/Session.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Roster.hpp"
#include "world/actor/combat/Combat.hpp"
#include "world/actor/component/Components.hpp"
#include "world/actor/projectile/PotionEffects.hpp"

#include <algorithm>
#include <string>

namespace perlin::server::actor {
    namespace {
        constexpr int kHeal = 6, kHarm = 7, kRegeneration = 10, kPoison = 19, kWither = 20;

        float amount(int base, const potions::Effect& effect, double scale) {
            return static_cast<float>(std::round((base << effect.amplifier) * scale));
        }
    }

    bool Potions::touch(Session& player, const PotionTouch& potion, uint64_t shooterId) const {
        if (player.Dead() || player.Spectator()) {
            return false;
        }
        const auto& level = world->ctx().get<Level>();
        Session* shooter = level.player(shooterId);
        const bool spared =
            shooterId && shooterId < kFirstActorId && shooterId != player.Id() && !level.rule("pvp");
        bool applied = false;
        for (const auto& effect : potions::kEffects) {
            if (effect.meta != potion.meta || (spared && potions::Harmful(effect.id))) {
                continue;
            }
            if (effect.id == kHeal) {
                if (const float health = amount(4, effect, potion.instantScale); health > 0) {
                    player.Heal(health);
                    applied = true;
                }
            } else if (effect.id == kHarm) {
                if (const float damage = amount(6, effect, potion.instantScale); damage > 0) {
                    applied |= player.Damage(damage, Session::DamageCause::Magic, potion.x, potion.z,
                                             shooter ? shooter->Name() : std::string(), shooter, 0.0f);
                }
            } else if (const int duration = potions::Duration(effect, potion.durationScale); duration > 0) {
                player.AddEffect(effect.id, effect.amplifier, duration);
                applied = true;
            }
        }
        return applied;
    }

    bool Potions::touch(entt::entity mob, const PotionTouch& potion, Session* shooter) const {
        if (!world->all_of<Creature>(mob) || world->any_of<Dying, Dragon>(mob)) {
            return false;
        }
        const bool undead = world->all_of<Undead>(mob), resistsPoison = world->all_of<ResistsPoison>(mob);
        bool applied = false;
        for (const auto& effect : potions::kEffects) {
            if (effect.meta != potion.meta) {
                continue;
            }
            if (world->all_of<Dying>(mob)) {
                break;
            }
            if (potions::Instant(effect)) {
                const bool heals = (effect.id == kHeal) != undead;
                const float strength = amount(heals ? 4 : 6, effect, potion.instantScale);
                if (strength <= 0) {
                    continue;
                }
                if (heals) {
                    auto& health = world->get<Health>(mob);
                    health.current = std::min(health.max, health.current + strength);
                    applied = true;
                } else {
                    applied |= Combat(*world).hurt(mob, {strength, potion.x, potion.z, shooter, 0.0f});
                }
            } else if ((effect.id == kRegeneration && !undead) || (effect.id == kPoison && !resistsPoison) ||
                       effect.id == kWither) {
                const int duration = potions::Duration(effect, potion.durationScale);
                if (duration <= 0) {
                    continue;
                }
                auto& current = world->get_or_emplace<Effects>(mob).active[effect.id];
                if (current.ticks && (current.amplifier > effect.amplifier ||
                                      (current.amplifier == effect.amplifier && current.ticks > duration))) {
                    continue;
                }
                current = {effect.amplifier, duration, shooter ? shooter->Id() : 0};
                applied = true;
            }
        }
        return applied;
    }
}
