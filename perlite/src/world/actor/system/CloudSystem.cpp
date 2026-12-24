#include "world/actor/system/CloudSystem.hpp"

#include "world/actor/combat/Potions.hpp"
#include "world/actor/projectile/Clouds.hpp"
#include "world/actor/projectile/PotionEffects.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace perlin::server::actor {
    namespace {
        constexpr float kVanishes = 0.5f;

        using Mobs = Query<Has<Creature>, Maybe<Creature, Dying, Dragon, Position, ActorId>>;

        struct Surroundings {
            const Mobs& mobs;
            const Level& level;
            Random& random;
            const Neighbours& neighbours;
            const Potions& potions;
            const Combat& combat;
        };

        void sprinkle(const Cloud& cloud, const Surroundings& around, const char* particle, float radius) {
            constexpr double kSeenFrom = 64;
            for (Session* player : around.level.players()) {
                const double dx = std::abs(player->X() - cloud.x), dz = std::abs(player->Z() - cloud.z);
                if ((cloud.potion ? std::hypot(dx, dz) : std::max(dx, dz)) > kSeenFrom) {
                    continue;
                }
                const double angle = around.random.between(0, 2 * std::numbers::pi);
                const double distance = radius > 0 ? radius * std::sqrt(around.random.between(0, 1)) : 0.0;
                player->SpawnParticle(particle, cloud.x + std::cos(angle) * distance, cloud.y + 0.2,
                                      cloud.z + std::sin(angle) * distance);
            }
        }

        bool covers(const Cloud& cloud, double x, double y, double z) {
            return std::abs(y - cloud.y) <= 1.0 && std::hypot(x - cloud.x, z - cloud.z) <= cloud.radius;
        }

        // The cloud shrinks with everyone it touches, and touches them again after two seconds.
        void touchPotion(Cloud& cloud, const Surroundings& around) {
            const PotionTouch touch{*cloud.potion, 0.25, 0.5, cloud.x, cloud.z};
            const auto ready = [&](uint64_t id) {
                const auto next = cloud.nextTouch.find(id);
                return cloud.radius >= kVanishes &&
                       (next == cloud.nextTouch.end() || next->second <= cloud.ticks);
            };
            const auto touched = [&](uint64_t id) {
                cloud.nextTouch[id] = cloud.ticks + potions::CloudReapply;
                cloud.radius += potions::CloudRadiusOnUse;
            };
            for (Session* player : around.level.players()) {
                if (ready(player->Id()) && !player->Dead() && !player->Spectator() &&
                    covers(cloud, player->X(), player->Y() - kEyeHeight, player->Z()) &&
                    around.potions.touch(*player, touch, cloud.owner)) {
                    touched(player->Id());
                }
            }
            Session* shooter = around.level.player(cloud.owner);
            around.neighbours.within(cloud.x, cloud.z, cloud.radius, [&](entt::entity mob) {
                const uint64_t id = around.mobs.find<ActorId>(mob)->value;
                const auto& at = *around.mobs.find<Position>(mob);
                if (ready(id) && covers(cloud, at.x, at.y, at.z) &&
                    around.potions.touch(mob, touch, shooter)) {
                    touched(id);
                }
            });
            std::erase_if(cloud.nextTouch, [&](const auto& entry) {
                return entry.second <= cloud.ticks;
            });
        }

        void spreadPotion(Cloud& cloud, const Surroundings& around) {
            const bool waits = cloud.ticks <= potions::CloudWait;
            if (!waits) {
                cloud.radius += cloud.growth;
                if (cloud.ticks % 5 == 0) {
                    touchPotion(cloud, around);
                }
            }
            if (cloud.radius >= kVanishes && cloud.ticks % 4 == 0) {
                sprinkle(cloud, around, "minecraft:mobspell_emitter", waits ? 0.0f : cloud.radius);
            }
        }

        // The breath carries Instant Damage II: 6 health every second to what stands in it.
        void spreadBreath(const Cloud& cloud, const Surroundings& around) {
            constexpr float kDamage = 6.0f;
            if (cloud.ticks % 4 == 0) {
                sprinkle(cloud, around, "minecraft:dragon_breath_lingering", cloud.radius);
            }
            if (cloud.ticks % 20 != 10) {
                return;
            }
            const auto inside = [&](double x, double z) {
                const double dx = x - cloud.x, dz = z - cloud.z;
                return dx * dx + dz * dz <= cloud.radius * cloud.radius;
            };
            for (Session* player : around.level.players()) {
                const double height = player->Y() - kEyeHeight - cloud.y;
                if (inside(player->X(), player->Z()) && height > -1.0 && height < 3.0 &&
                    !player->Creative() && !player->Spectator()) {
                    player->Damage(kDamage, Session::DamageCause::Magic, cloud.x, cloud.z,
                                   "minecraft:ender_dragon");
                }
            }
            around.neighbours.within(cloud.x, cloud.z, cloud.radius, [&](entt::entity mob) {
                const auto& at = *around.mobs.find<Position>(mob);
                if (around.mobs.has<Creature>(mob) && !around.mobs.hasAny<Dying, Dragon>(mob) &&
                    inside(at.x, at.z) && std::abs(at.y - cloud.y) < 3.0) {
                    around.combat.hurt(mob, {kDamage, cloud.x, cloud.z, nullptr, 0.0f});
                }
            });
        }
    }

    void spreadClouds(Mobs mobs, SharedWrite<Clouds> clouds, Shared<Level> level, SharedWrite<Random> random,
                      Neighbours neighbours, Potions potions, Combat combat) {
        const Surroundings around{mobs, *level, *random, neighbours, potions, combat};
        const auto over = [](const Cloud& cloud) {
            return cloud.ticks >= cloud.duration || cloud.radius < kVanishes;
        };
        for (auto& cloud : clouds->clouds) {
            ++cloud.ticks;
            if (!cloud.potion) {
                cloud.radius += cloud.growth;
            }
            if (over(cloud)) {
                continue;
            }
            if (cloud.potion) {
                spreadPotion(cloud, around);
            } else {
                spreadBreath(cloud, around);
            }
        }
        std::erase_if(clouds->clouds, over);
    }
}
