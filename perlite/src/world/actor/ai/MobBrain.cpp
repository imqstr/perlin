#include "world/actor/ActorInternal.hpp"

namespace perlin::server {
    void ActorManager::Think(Mob& m) {
        if (m.projectile) {
            TickProjectile(m);
            return;
        }
        const MobDef& d = *m.def;
        const MobType* type = MobRegistry::Instance().TypeOf(m.def);
        static const VanillaBrain fallback;
        const VanillaBrain& brain = type ? type->brain : fallback;
        const double targetRange =
            brain.playerRange > 0 ? brain.playerRange : ((d.flags & mobflag::Ranged) ? 16.0 : 24.0);
        const int forget = brain.forgetTicks >= 0 ? brain.forgetTicks
                                                  : (d.id == std::string_view("minecraft:zombie") ||
                                                             d.id == std::string_view("minecraft:husk")
                                                         ? 340
                                                         : 60);
        const auto& ranged = server.Config().difficulty == 3 && brain.hardRanged.minTicks > 0
                                 ? brain.hardRanged
                                 : brain.ranged;
        const double attackRange = ranged.radius > 0 ? ranged.radius : 15.0;
        const bool hostile = (d.flags & mobflag::Hostile) != 0;
        const bool flying = (d.flags & mobflag::Fly) != 0;
        const bool swimmer = (d.flags & mobflag::Aquatic) != 0;
        double speed = d.speed * (m.baby ? 1.5 : 1.0);
        if (!m.apiAiEnabled) {
            // Disable decisions, not environmental simulation or knockback/physics.
            m.hasGoal = false;
            m.target = 0;
            m.angry = false;
            m.fuse = -1;
            if (server.Config().difficulty == 0 && hostile && !m.persistent) {
                m.health = 0;
                return;
            }
            if (d.flags & mobflag::Burns) {
                const bool sky = SurfaceY(int(std::floor(m.x)), int(std::floor(m.z))) <= m.y + d.height;
                m.burning = Day() && sky && !m.inWater && !server.Raining() && !m.baby;
                if (m.burning && ++m.burnTicks % 20 == 0)
                    Hurt(m, 1.f, m.x, m.z, nullptr);
            }
            return;
        }
        auto steer = [&](Session* target) {
            if (m.hasGoal) {
                double gx = m.goalX, gy = target ? target->Y() - 1.62 : m.goalY, gz = m.goalZ;
                if (!flying && !swimmer && !m.inWater)
                    Navigate(m, gx, gy, gz);
                const double dx = gx - m.x, dz = gz - m.z;
                const double dist = std::sqrt(dx * dx + dz * dz);
                if (dist < 0.5 && !target && m.groundPath.empty() &&
                    (!m.apiNavigationTicks || !(flying || (swimmer && m.inWater)) ||
                     std::abs(gy - m.y) < 0.5)) {
                    m.hasGoal = false;
                } else {
                    const double step = speed * (m.onGround || flying || m.inWater ? 0.45 : 0.08);
                    m.vx += dx / std::max(dist, 0.01) * step * 0.35;
                    m.vz += dz / std::max(dist, 0.01) * step * 0.35;
                    const double hv = std::sqrt(m.vx * m.vx + m.vz * m.vz);
                    if (hv > step && hv > 0) {
                        m.vx *= step / hv;
                        m.vz *= step / hv;
                    }
                    if (!flying && !swimmer && m.onGround && gy > m.y + 0.4)
                        m.vy = 0.42;
                    if (flying || (swimmer && m.inWater))
                        m.vy += std::clamp((m.goalY - m.y) * 0.02, -0.05, 0.05);
                    const float want = static_cast<float>(std::atan2(-dx, dz) * 180.0 / kPi);
                    float diff = std::fmod(want - m.yaw + 540.0f, 360.0f) - 180.0f;
                    m.yaw += std::clamp(diff, -30.0f, 30.0f);
                    if (!target)
                        m.headYaw = m.yaw;
                    if (!flying && !m.inWater && m.onGround && !target) {
                        const int ax = static_cast<int>(std::floor(m.x + dx / std::max(dist, 0.01)));
                        const int az = static_cast<int>(std::floor(m.z + dz / std::max(dist, 0.01)));
                        const int by = static_cast<int>(std::floor(m.y));
                        if (!Solid(ax + 0.5, by - 0.5, az + 0.5) && !Solid(ax + 0.5, by - 1.5, az + 0.5) &&
                            !Solid(ax + 0.5, by - 2.5, az + 0.5))
                            m.hasGoal = false, m.vx = 0, m.vz = 0;
                        const uint16_t ahead = World().GetBlock(ax, by, az);
                        const uint16_t below = World().GetBlock(ax, by - 1, az);
                        if (BlockRegistry::Instance().Name(ahead).contains("lava") ||
                            BlockRegistry::Instance().Name(below).contains("lava"))
                            m.hasGoal = false, m.vx = 0, m.vz = 0;
                    }
                }
            } else {
                m.groundPath.clear();
                m.pathIndex = 0;
            }
        };
        if (m.apiNavigationTicks > 0) {
            if (server.Config().difficulty == 0 && hostile && !m.persistent) {
                m.health = 0;
                return;
            }
            if (d.flags & mobflag::Burns) {
                const bool sky = SurfaceY(int(std::floor(m.x)), int(std::floor(m.z))) <= m.y + d.height;
                m.burning = Day() && sky && !m.inWater && !server.Raining() && !m.baby;
                if (m.burning && ++m.burnTicks % 20 == 0)
                    Hurt(m, 1.f, m.x, m.z, nullptr);
            }
            m.target = 0;
            m.angry = false;
            m.fuse = -1;
            m.goalX = m.apiGoalX;
            m.goalY = m.apiGoalY;
            m.goalZ = m.apiGoalZ;
            m.hasGoal = true;
            speed *= m.apiNavigationSpeed;
            steer(nullptr);
            --m.apiNavigationTicks;
            if (!m.hasGoal && std::hypot(m.x - m.apiGoalX, m.z - m.apiGoalZ) < 0.5 &&
                std::abs(m.y - m.apiGoalY) < 1.0)
                m.apiNavigationTicks = 0;
            if (!m.apiNavigationTicks) {
                m.hasGoal = false;
                m.groundPath.clear();
                m.pathIndex = 0;
            }
            return;
        }
        Session* target = nullptr;
        if (m.target && !m.tameOwner.empty() && m.target == m.owner) {
            m.target = 0;
            m.angry = false;
        }
        if (m.target) {
            target = server.FindSession(m.target);
            if (!target || !target->InGame() || target->DimensionId() != dimension || target->Dead() ||
                target->GameMode() == 1 || target->Spectator()) {
                m.target = 0;
                m.angry = false;
                target = nullptr;
            }
        }
        if (hostile && !target && server.Config().difficulty > 0 && m.age % 10 == 0 &&
            MobRegistry::Instance().BehaviorOf(m.def).AutoTargets(m))
            if (Session* s = Nearest(m, targetRange, true, brain.mustSee))
                m.target = s->Id(), target = s, m.unseenTicks = 0;
        // A target out of sight for long enough (must_see_forget_duration, three seconds by
        // default) is let go, unless the mob was hurt by it.
        if (target && hostile && !m.angry && brain.mustSee && m.age % 5 == 0) {
            if (CanSee(m, target->X(), target->Y(), target->Z()))
                m.unseenTicks = 0;
            else if ((m.unseenTicks += 5) >= forget) {
                m.target = 0;
                target = nullptr;
                m.unseenTicks = 0;
            }
        }
        if (server.Config().difficulty == 0 && hostile && !m.persistent) {
            m.health = 0;
            return;
        }
        if (d.flags & mobflag::Burns) {
            const bool sky = SurfaceY(static_cast<int>(std::floor(m.x)), static_cast<int>(std::floor(m.z))) <=
                             m.y + d.height;
            m.burning = Day() && sky && !m.inWater && !server.Raining() && !m.baby;
            if (m.burning && ++m.burnTicks % 20 == 0)
                Hurt(m, 1.0f, m.x, m.z, nullptr);
        }
        if (m.sitting && !m.tameOwner.empty() && !target) {
            m.panicTicks = 0;
            AnimalGoal(m);
        } else if (m.panicTicks > 0) {
            m.panicTicks--;
            if (!m.hasGoal || m.goalTicks <= 0) {
                const double a = std::uniform_real_distribution<double>(0, 2 * kPi)(rng);
                m.goalX = m.x + std::cos(a) * 8;
                m.goalZ = m.z + std::sin(a) * 8;
                m.goalY = m.y;
                m.hasGoal = true;
                m.goalTicks = 40;
            }
            speed *= 1.6;
        } else if (target) {
            const double dx = target->X() - m.x, dz = target->Z() - m.z, dy = (target->Y() - 1.62) - m.y;
            const double dist = std::sqrt(dx * dx + dz * dz);
            if (d.flags & mobflag::Explodes) {
                const double fullDistance = std::hypot(dist, dy);
                const bool swell = fullDistance < (m.fuse >= 0 ? brain.swellStop : brain.swellStart) &&
                                   CanSee(m, target->X(), target->Y(), target->Z());
                if (swell) {
                    if (m.fuse < 0)
                        m.fuse = 0;
                    m.hasGoal = false;
                } else if (m.fuse >= 0)
                    m.fuse = -1;
            }
            if (d.flags & mobflag::Ranged) {
                // ranged_attack: walk in while the target is past the attack range or out of
                // sight, stand and shoot once in range and seen.
                const bool seen =
                    m.age % 2 == 0 ? (m.sees = CanSee(m, target->X(), target->Y(), target->Z())) : m.sees;
                m.hasGoal = dist > attackRange || !seen;
                m.goalX = target->X();
                m.goalZ = target->Z();
                m.goalY = target->Y();
                if (m.shootCooldown > 0)
                    m.shootCooldown--;
                else if (dist <= attackRange && seen) {
                    Shoot(m, *target);
                    m.shootCooldown =
                        ranged.minTicks > 0
                            ? std::uniform_int_distribution<int>(ranged.minTicks, ranged.maxTicks)(rng)
                            : 60;
                }
            } else if (m.fuse < 0) {
                m.goalX = target->X();
                m.goalZ = target->Z();
                m.goalY = target->Y();
                m.hasGoal = true;
                m.goalTicks = 20;
                const MobBody body = MobRegistry::Instance().BodyOf(m);
                const double reach = (body.width + 0.9) * brain.meleeReach;
                const float baseDamage = m.damage >= 0 ? m.damage : d.damage;
                if (brain.meleeReach > 0 && dist < reach + 0.5 && std::abs(dy) < 2.0 &&
                    m.attackCooldown <= 0 && baseDamage > 0 &&
                    CanSee(m, target->X(), target->Y(), target->Z())) {
                    float damage = baseDamage;
                    if (server.Config().difficulty == 1)
                        damage = std::min(damage / 2.0f + 1.0f, damage);
                    else if (server.Config().difficulty == 3)
                        damage *= 1.5f;
                    target->Damage(damage, Session::DamageCause::Mob, m.x, m.z, d.id);
                    m.attackCooldown = brain.meleeCooldown;
                    for (Session* s : server.PlayersIn(dimension))
                        s->MobEvent(m.id, 4, 0);
                }
            }
            speed *= hostile ? brain.meleeSpeed : 1.4;
            m.headYaw = static_cast<float>(std::atan2(-dx, dz) * 180.0 / kPi);
            m.pitch = static_cast<float>(-std::atan2(dy + 1.62 - d.height * 0.85, std::max(0.01, dist)) *
                                         180.0 / kPi);
        } else if (!AnimalGoal(m)) {
            Session* tempter = nullptr;
            if (*d.tempt && m.age % 5 == 0)
                if (Session* s = Nearest(m, 10.0, false)) {
                    const ItemStack& held = s->Inventory().main[static_cast<size_t>(s->Inventory().selected)];
                    if (!held.Empty())
                        if (const CatalogItem* item = BlockCatalog::Instance().ItemById(held.networkId)) {
                            const std::string n = item->name.substr(item->name.find(':') + 1);
                            std::istringstream list(d.tempt);
                            std::string t;
                            while (std::getline(list, t, ','))
                                if (t == n)
                                    tempter = s;
                        }
                }
            if (tempter) {
                m.goalX = tempter->X();
                m.goalZ = tempter->Z();
                m.goalY = tempter->Y();
                const double dx = m.goalX - m.x, dz = m.goalZ - m.z;
                m.hasGoal = dx * dx + dz * dz > 4.0;
                m.goalTicks = 20;
                m.headYaw = static_cast<float>(std::atan2(-dx, dz) * 180.0 / kPi);
            } else if (!m.hasGoal || m.goalTicks <= 0) {
                m.hasGoal = false;
                if (rng() %
                        (brain.strollInterval > 0 ? brain.strollInterval : (flying || swimmer ? 40 : 120)) ==
                    0) {
                    const double a = std::uniform_real_distribution<double>(0, 2 * kPi)(rng);
                    const double r = 3 + rng() % 8;
                    m.goalX = m.x + std::cos(a) * r;
                    m.goalZ = m.z + std::sin(a) * r;
                    m.goalY =
                        m.y + (flying || swimmer ? static_cast<double>(static_cast<int>(rng() % 7) - 3) : 0);
                    m.hasGoal = true;
                    m.goalTicks = 120;
                } else if (m.age % 40 == 0) {
                    if (Session* s = Nearest(m, 8.0, false)) {
                        if (rng() % 3 == 0)
                            m.headYaw =
                                static_cast<float>(std::atan2(-(s->X() - m.x), s->Z() - m.z) * 180.0 / kPi);
                    }
                }
            }
        }
        if (!target && m.panicTicks <= 0)
            speed *= brain.strollSpeed;
        if (!target && (d.flags & mobflag::Explodes) && m.fuse >= 0)
            m.fuse = -1;
        if (m.fuse >= 0) {
            if (++m.fuse >= brain.fuseTicks) {
                Explode(m);
                return;
            }
        }
        if (m.attackCooldown > 0)
            m.attackCooldown--;
        if (m.goalTicks > 0)
            m.goalTicks--;
        if (swimmer && !m.inWater) {
            if (m.onGround && m.age % 10 == 0)
                m.vy = 0.3, m.vx += (static_cast<int>(rng() % 100) - 50) / 500.0,
                m.vz += (static_cast<int>(rng() % 100) - 50) / 500.0;
            if (m.age % 20 == 0)
                Hurt(m, 1.0f, m.x, m.z, nullptr);
            return;
        }
        steer(target);
    }

    void ActorManager::Navigate(Mob& m, double& x, double& y, double& z) {
        using navigation::Node;
        const Node start{static_cast<int>(std::floor(m.x)), static_cast<int>(std::floor(m.y + 0.1)),
                         static_cast<int>(std::floor(m.z))};
        const Node goal{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)),
                        static_cast<int>(std::floor(z))};
        auto hazard = [&](Node n) {
            if (!World().Peek({n.x >> 4, n.z >> 4}))
                return true;
            for (int dy : {-1, 0}) {
                const auto name = BlockRegistry::Instance().Name(World().GetBlock(n.x, n.y + dy, n.z));
                if (name.contains("lava") || name.contains("fire") || name.contains("cactus") ||
                    name.contains("magma"))
                    return true;
            }
            return false;
        };
        auto stand = [&](Node n) {
            return n.y >= kMinY && n.y < kMinY + kHeight - 1 && !hazard(n) &&
                   Solid(n.x + .5, n.y - .25, n.z + .5) && !Collides(m, n.x + .5, n.y, n.z + .5);
        };
        auto move = [&](Node a, Node b) {
            if (b.y > a.y && Collides(m, a.x + .5, b.y, a.z + .5))
                return false;
            if (b.y < a.y && Collides(m, b.x + .5, a.y, b.z + .5))
                return false;
            return true;
        };
        if (navigation::Distance(m.pathTarget, goal) > 3) {
            m.groundPath.clear();
            m.pathIndex = 0;
        }
        while (m.pathIndex < m.groundPath.size()) {
            const Node n = m.groundPath[m.pathIndex];
            if (std::abs(n.x + .5 - m.x) < .38 && std::abs(n.z + .5 - m.z) < .38 &&
                std::abs(n.y - m.y) < .75) {
                ++m.pathIndex;
                continue;
            }
            if (!stand(n)) {
                m.groundPath.clear();
                m.pathIndex = 0;
            }
            break;
        }
        if (m.pathIndex >= m.groundPath.size()) {
            m.groundPath.clear();
            m.pathIndex = 0;
        }
        // Straight unobstructed paths need no search; sample a short look-ahead.
        if (m.groundPath.empty() && m.onGround && m.age >= m.pathRetryAge && navigationBudget > 0) {
            const double dx = x - m.x, dz = z - m.z, len = std::hypot(dx, dz);
            bool blocked = false;
            for (double d = .8; d < std::min(4.0, len + .1); d += .8) {
                double nx = m.x + dx * d / len, nz = m.z + dz * d / len;
                Node n{static_cast<int>(std::floor(nx)), start.y, static_cast<int>(std::floor(nz))};
                if (!stand(n)) {
                    blocked = true;
                    break;
                }
            }
            if (blocked && len > 1.0) {
                --navigationBudget;
                m.groundPath = navigation::Find(start, goal, stand, move);
                m.pathTarget = goal;
                m.pathRetryAge = m.age + 20;
            }
        }
        if (m.pathIndex < m.groundPath.size()) {
            const Node n = m.groundPath[m.pathIndex];
            x = n.x + .5;
            y = n.y;
            z = n.z + .5;
        }
    }
}
