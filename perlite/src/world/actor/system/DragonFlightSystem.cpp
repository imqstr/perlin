#include "world/actor/system/DragonFlightSystem.hpp"

#include "world/actor/boss/DragonBody.hpp"
#include "world/actor/projectile/Clouds.hpp"
#include "world/level/end/DragonFight.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace perlin::server::actor {
    namespace {
        constexpr double kCruise = 0.9;

        struct Flying {
            Dragon& dragon;
            Orbit& orbit;
            Position& position;
            Velocity& velocity;
            Rotation& rotation;
            uint64_t id;
            double podium;
            const Level& level;
            Random& random;
            DragonFight& fight;

            void enter(DragonPhase phase) const {
                dragon.phase = phase;
                dragon.ticks = 0;
            }
            void circle() const {
                enter(DragonPhase::Holding);
                orbit.node = -1;
            }
            double distanceSquared(double x, double y, double z) const {
                return (x - position.x) * (x - position.x) + (y - position.y) * (y - position.y) +
                       (z - position.z) * (z - position.z);
            }
            void sound(const char* name, const Position& at) const {
                for (Session* player : level.players()) {
                    player->PlaySoundTo(name, at.x, at.y, at.z, 4.0f, 1.0f);
                }
            }

            // It turns and climbs gradually, like the game's dragon steering.
            void towards(double x, double y, double z, double speed) const {
                const double dx = x - position.x, dy = y - position.y, dz = z - position.z;
                const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
                Velocity wanted;
                if (distance > 1e-6) {
                    const double step = std::min(speed, distance);
                    wanted = {dx / distance * step, dy / distance * step, dz / distance * step};
                }
                velocity.x += (wanted.x - velocity.x) * 0.08;
                velocity.y += (wanted.y - velocity.y) * 0.1;
                velocity.z += (wanted.z - velocity.z) * 0.08;
                position = {position.x + velocity.x, position.y + velocity.y, position.z + velocity.z};
                const double flat = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
                if (flat > 0.02) {
                    rotation.yaw = rotation.headYaw =
                        static_cast<float>(std::atan2(-velocity.x, velocity.z) * 180.0 / std::numbers::pi);
                }
                rotation.pitch = static_cast<float>(std::clamp(
                    -std::atan2(velocity.y, std::max(flat, 0.01)) * 180.0 / std::numbers::pi, -45.0, 45.0));
            }
        };

        // The outer ring while crystals stand, the middle one after; now and then it turns round.
        void chooseNode(const Flying& self, bool outer) {
            auto& orbit = self.orbit;
            const int first = outer ? 0 : 12, count = outer ? 12 : 8;
            if (self.random.oneIn(8)) {
                orbit.clockwise = !orbit.clockwise;
            }
            if (orbit.node >= first && orbit.node < first + count) {
                orbit.node = first + (orbit.node - first + (orbit.clockwise ? count - 1 : 1)) % count;
                return;
            }
            double nearest = std::numeric_limits<double>::max();
            for (int node = first; node < first + count; ++node) {
                const auto at = self.fight.Node(node);
                if (const double distance = self.distanceSquared(at[0], self.position.y, at[2]);
                    distance < nearest) {
                    nearest = distance;
                    orbit.node = node;
                }
            }
        }

        // Lands, goes after a player or flies on to the next node.
        void chooseNext(const Flying& self, Change<Target>& targets, entt::entity actor) {
            const int crystals = self.fight.CrystalsAlive();
            if (self.random.oneIn(crystals + 3)) {
                self.enter(DragonPhase::Approaching);
                return;
            }
            if (const Session* player = self.level.nearestPrey(self.position, 64.0)) {
                const double x = player->X(), z = player->Z(),
                             y = player->Y() - kEyeHeight - self.fight.PortalY();
                const double fromPodium = (x * x + y * y + z * z) / 512.0;
                if (self.random.oneIn(static_cast<int>(std::abs(fromPodium)) + 2) ||
                    self.random.oneIn(crystals + 2)) {
                    self.enter(DragonPhase::Strafing);
                    self.dragon.flames = 0;
                    targets.put(actor, {player->Id()});
                    return;
                }
            }
            chooseNode(self, crystals > 0);
        }

        void hold(const Flying& self, Change<Target>& targets, entt::entity actor) {
            if (self.orbit.node < 0) {
                chooseNext(self, targets, actor);
            }
            if (self.dragon.phase != DragonPhase::Holding) {
                return;
            }
            const auto node = self.fight.Node(self.orbit.node);
            self.towards(node[0], node[1], node[2], kCruise);
            const double distance = self.distanceSquared(node[0], node[1], node[2]);
            if (distance < 100.0 || distance > 22500.0 || self.dragon.ticks > 600) {
                self.dragon.ticks = 0;
                chooseNext(self, targets, actor);
            }
        }

        // Swoops at the player, and spits a fireball once it has faced them for a moment.
        void strafe(const Flying& self, const Session* target, const Spawner& spawner) {
            if (!target || self.dragon.ticks > 400) {
                self.circle();
                return;
            }
            const double x = target->X(), y = target->Y() - kEyeHeight, z = target->Z();
            const double lift =
                std::min(0.4 + std::hypot(x - self.position.x, z - self.position.z) / 80.0 - 1.0, 10.0);
            self.towards(x, y + lift + 6.0, z, kCruise);
            const double dx = x - self.position.x, dz = z - self.position.z;
            auto& flames = self.dragon.flames;
            if (self.distanceSquared(x, y + 1.0, z) >= 4096.0) {
                flames = std::max(0, flames - 1);
                return;
            }
            const auto head = dragonHead(self.position, self.rotation);
            const double facing =
                (head.forwardX * dx + head.forwardZ * dz) / std::max(1e-6, std::hypot(dx, dz));
            if (++flames < 5 || facing <= 0.94) {
                return;
            }
            const Position mouth{head.x, self.position.y + 1.0, head.z};
            const double ax = x - mouth.x, ay = y + 0.9 - mouth.y, az = z - mouth.z;
            const double length = std::max(1e-6, std::sqrt(ax * ax + ay * ay + az * az));
            spawner.projectile(ProjectileType::DragonFireball, mouth.x, mouth.y, mouth.z, ax / length * 1.5,
                               ay / length * 1.5, az / length * 1.5, self.id, false);
            self.sound("mob.enderdragon.shoot", mouth);
            flames = 0;
            self.circle();
        }

        void land(const Flying& self) {
            const double y = self.podium + 4.0;
            self.towards(0.5, y, 0.5, 0.5);
            if (self.distanceSquared(0.5, y, 0.5) >= 1.5 && self.dragon.ticks <= 300) {
                return;
            }
            self.position = {0.5, y, 0.5};
            self.velocity = {};
            self.enter(DragonPhase::Scanning);
            self.dragon.flames = 0;
            self.dragon.damageWhileSitting = 0;
        }

        // Turns to the nearest player within 20 blocks and breathes at them; with nobody close for five
        // seconds it takes off, charging at someone up to 150 blocks away.
        void scan(const Flying& self) {
            auto& dragon = self.dragon;
            if (const Session* close = self.level.nearestPrey(self.position, 20.0)) {
                const float wanted = static_cast<float>(
                    std::atan2(-(close->X() - self.position.x), close->Z() - self.position.z) * 180.0 /
                    std::numbers::pi);
                const float turn = std::remainder(wanted - self.rotation.yaw, 360.0f);
                self.rotation.yaw += std::clamp(turn, -10.0f, 10.0f);
                self.rotation.headYaw = self.rotation.yaw;
                if (dragon.ticks > 25) {
                    self.enter(DragonPhase::Roaring);
                    self.sound("mob.enderdragon.growl", self.position);
                }
            } else if (dragon.ticks >= 100) {
                if (const Session* distant = self.level.nearestPrey(self.position, 150.0)) {
                    dragon.goalX = distant->X();
                    dragon.goalY = distant->Y() - kEyeHeight;
                    dragon.goalZ = distant->Z();
                    self.enter(DragonPhase::Charging);
                } else {
                    self.enter(DragonPhase::TakingOff);
                }
            }
        }

        // Ten seconds of breath on the ground in front of it.
        void breathe(const Flying& self, std::vector<Cloud>& clouds, Outbox& outbox) {
            constexpr int kBreath = 68;
            auto& dragon = self.dragon;
            if (dragon.ticks == 10) {
                const auto head = dragonHead(self.position, self.rotation);
                auto ground = blockAt(head.x, self.position.y, head.z);
                while (ground.y > 0 && !BlockSolid(self.level.block(ground))) {
                    --ground.y;
                }
                clouds.push_back({.x = head.x,
                                  .y = ground.y + 1.0,
                                  .z = head.z,
                                  .radius = 5.0f,
                                  .duration = 200,
                                  .owner = self.id});
            }
            if (dragon.ticks >= 10 && dragon.ticks % 10 == 0) {
                outbox.events.push_back({self.id, kBreath});
            }
            if (dragon.ticks < 200) {
                return;
            }
            if (dragon.flames >= 4) {
                self.enter(DragonPhase::TakingOff);
                dragon.flames = 0;
            } else {
                self.enter(DragonPhase::Scanning);
            }
        }

        void takeOff(const Flying& self) {
            auto& dragon = self.dragon;
            if (dragon.ticks == 1) {
                const auto head = dragonHead(self.position, self.rotation);
                dragon.goalX = 0.5 - head.forwardX * 40.0;
                dragon.goalY = self.podium + 40.0;
                dragon.goalZ = 0.5 - head.forwardZ * 40.0;
            }
            self.towards(dragon.goalX, dragon.goalY, dragon.goalZ, kCruise);
            if (std::abs(self.position.y - dragon.goalY) < 6.0 || dragon.ticks > 300) {
                self.circle();
            }
        }

        void charge(const Flying& self) {
            const auto& dragon = self.dragon;
            self.towards(dragon.goalX, dragon.goalY, dragon.goalZ, 1.5);
            const double distance = self.distanceSquared(dragon.goalX, dragon.goalY, dragon.goalZ);
            if (distance < 100.0 || distance > 22500.0 || dragon.ticks > 200) {
                self.circle();
            }
        }
    }

    void flyDragon(Self<ReadWrite<Dragon>, ReadWrite<Orbit>, ReadWrite<Position>, ReadWrite<Velocity>,
                        ReadWrite<Rotation>, Read<ActorId>, Maybe<Target>>
                       self,
                   Change<Target> targets, Change<Sitting> sitting, Shared<Level> level,
                   SharedWrite<Random> random, SharedWrite<Clouds> clouds, SharedWrite<Outbox> outbox,
                   Spawner spawner) {
        const auto [dragon, orbit, position, velocity, rotation, id] = *self;
        auto& fight = level->server.Fight();
        const double podium = fight.PortalY() > 0 ? fight.PortalY() : 64.0;
        const Flying flying{dragon,   orbit,  position, velocity, rotation,
                            id.value, podium, *level,   *random,  fight};
        sitting.set(self, dragon.phase == DragonPhase::Scanning || dragon.phase == DragonPhase::Roaring ||
                              dragon.phase == DragonPhase::Flaming);
        switch (dragon.phase) {
        case DragonPhase::Holding:
            hold(flying, targets, self);
            break;
        case DragonPhase::Strafing: {
            const auto* target = self.find<Target>();
            const Session* player = target ? level->player(target->player) : nullptr;
            strafe(flying, player && attackable(*player) ? player : nullptr, spawner);
            break;
        }
        case DragonPhase::Approaching:
            flying.towards(0.5, podium + 20.0, 0.5, kCruise);
            if (std::hypot(position.x - 0.5, position.z - 0.5) < 12.0 || dragon.ticks > 600) {
                flying.enter(DragonPhase::Landing);
            }
            break;
        case DragonPhase::Landing:
            land(flying);
            break;
        case DragonPhase::Scanning:
            scan(flying);
            break;
        case DragonPhase::Roaring:
            if (dragon.ticks >= 40) {
                flying.enter(DragonPhase::Flaming);
                ++dragon.flames;
            }
            break;
        case DragonPhase::Flaming:
            breathe(flying, clouds->clouds, *outbox);
            break;
        case DragonPhase::TakingOff:
            takeOff(flying);
            break;
        case DragonPhase::Charging:
            charge(flying);
            break;
        }
    }
}
