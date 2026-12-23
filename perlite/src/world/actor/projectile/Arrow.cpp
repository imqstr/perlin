// Projectiles: arrows, snowballs, eggs, ender pearls and bottles o' enchanting. Each tick a projectile
// sweeps the segment it travels along against the blocks and the bodies of players and mobs, so a
// fast arrow cannot pass through anything; the nearest hit wins. Arrows stick in blocks and can be
// picked up; the thrown ones break where they land and do their thing.
#include "world/actor/ActorInternal.hpp"
#include "world/actor/projectile/Fishing.hpp"
#include "world/actor/projectile/PotionEffects.hpp"
#include "world/actor/projectile/ProjectileRules.hpp"
#include "world/actor/projectile/FireworkRules.hpp"

namespace perlin::server {
    const MobDef* ActorManager::ProjectileDef(int type) {
        static const MobDef arrow{"minecraft:arrow", 0.25f, 0.25f, 1, 0, 2, 0, "", "", ""};
        static const MobDef snowball{"minecraft:snowball", 0.25f, 0.25f, 1, 0, 0, 0, "", "", ""};
        static const MobDef egg{"minecraft:egg", 0.25f, 0.25f, 1, 0, 0, 0, "", "", ""};
        static const MobDef pearl{"minecraft:ender_pearl", 0.25f, 0.25f, 1, 0, 0, 0, "", "", ""};
        static const MobDef bottle{"minecraft:xp_bottle", 0.25f, 0.25f, 1, 0, 0, 0, "", "", ""};
        static const MobDef fireball{"minecraft:dragon_fireball", 1.0f, 1.0f, 1, 0, 0, 0, "", "", ""};
        static const MobDef hook{"minecraft:fishing_hook", 0.25f, 0.25f, 1, 0, 0, 0, "", "", ""};
        static const MobDef trident{"minecraft:thrown_trident", 0.25f, 0.35f, 1, 0, 0, 0, "", "", ""};
        static const MobDef wind{
            "minecraft:wind_charge_projectile", 0.3125f, 0.3125f, 1, 0, 0, 0, "", "", ""};
        static const MobDef potion{"minecraft:splash_potion", 0.25f, 0.25f, 1, 0, 0, 0, "", "", ""};
        static const MobDef lingering{"minecraft:lingering_potion", 0.25f, 0.25f, 1, 0, 0, 0, "", "", ""};
        static const MobDef rocket{"minecraft:fireworks_rocket", 0.25f, 0.25f, 1, 0, 0, 0, "", "", ""};
        switch (type) {
        case projectile::LingeringPotion:
            return &lingering;
        case projectile::Firework:
            return &rocket;
        case projectile::Trident:
            return &trident;
        case projectile::WindCharge:
            return &wind;
        case projectile::SplashPotion:
            return &potion;
        case fishing::Hook:
            return &hook;
        case projectile::Arrow:
            return &arrow;
        case projectile::Snowball:
            return &snowball;
        case projectile::Egg:
            return &egg;
        case projectile::EnderPearl:
            return &pearl;
        case projectile::DragonFireball:
            return &fireball;
        default:
            return &bottle;
        }
    }

    namespace {
        // Where the segment from (x, y, z) along (dx, dy, dz) first enters the box, as a fraction
        // of the segment, or a negative number when it misses.
        double SweepBox(double x, double y, double z, double dx, double dy, double dz, double minX,
                        double minY, double minZ, double maxX, double maxY, double maxZ) {
            double t0 = 0.0, t1 = 1.0;
            const double origin[3] = {x, y, z}, dir[3] = {dx, dy, dz};
            const double lo[3] = {minX, minY, minZ}, hi[3] = {maxX, maxY, maxZ};
            for (int a = 0; a < 3; a++) {
                if (std::abs(dir[a]) < 1e-12) {
                    if (origin[a] < lo[a] || origin[a] > hi[a])
                        return -1.0;
                    continue;
                }
                double ta = (lo[a] - origin[a]) / dir[a], tb = (hi[a] - origin[a]) / dir[a];
                if (ta > tb)
                    std::swap(ta, tb);
                t0 = std::max(t0, ta);
                t1 = std::min(t1, tb);
                if (t0 > t1)
                    return -1.0;
            }
            return t0;
        }
    }

    Mob* ActorManager::SpawnProjectile(int type, double x, double y, double z, double vx, double vy,
                                       double vz, uint64_t owner, bool pickup, const ItemStack* ammunition) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(vx) ||
            !std::isfinite(vy) || !std::isfinite(vz))
            return nullptr;
        Mob m;
        m.def = ProjectileDef(type);
        if (ammunition) {
            m.pickupItem = ammunition->networkId;
            m.pickupMeta = ammunition->meta;
        }
        if (type == projectile::Firework && ammunition) {
            const auto spec = fireworks::Read(*ammunition);
            m.rocketLifetime =
                fireworks::Lifetime(spec, static_cast<int>(rng() % 6), static_cast<int>(rng() % 7));
            m.rocketStars = spec.stars;
            m.carriedItem = std::make_shared<ItemStack>(*ammunition);
            m.carriedItem->count = 1;
            m.carriedItem->stackId = 0;
        }
        if (type == projectile::Trident && ammunition) {
            m.carriedItem = std::make_shared<ItemStack>(*ammunition);
            m.carriedItem->count = 1;
            m.carriedItem->stackId = 0;
        }
        m.kind = actorkind::Projectile;
        m.projectile = true;
        m.shot = static_cast<uint8_t>(type);
        m.canPickup = pickup;
        m.id = nextId++;
        m.x = x;
        m.y = y;
        m.z = z;
        m.vx = vx;
        m.vy = vy;
        m.vz = vz;
        m.owner = owner;
        m.health = 1;
        m.persistent = true;
        const double flat = std::sqrt(vx * vx + vz * vz);
        m.yaw = m.headYaw = static_cast<float>(std::atan2(-vx, vz) * 180.0 / kPi);
        m.pitch = static_cast<float>(-std::atan2(vy, flat) * 180.0 / kPi);
        Mob& added = Add(m);
        for (Session* s : server.PlayersIn(dimension)) {
            s->ShowMob(added);
            s->MobMotion(added);
        }
        added.lastX = static_cast<float>(x);
        added.lastY = static_cast<float>(y);
        added.lastZ = static_cast<float>(z);
        added.lastYaw = added.yaw;
        added.lastHead = added.headYaw;
        added.lastFlags = Flags(added);
        return &added;
    }

    void ActorManager::Shoot(Mob& m, Session& at) {
        const double sx = m.x, sy = m.y + MobRegistry::Instance().BodyOf(m).height * 0.85, sz = m.z;
        const double dx = at.X() - sx, dy = (at.Y() - 0.6) - sy, dz = at.Z() - sz;
        const double flat = std::sqrt(dx * dx + dz * dz);
        const double len = std::max(0.01, std::sqrt(dx * dx + dy * dy + dz * dz));
        // power 1.6 and an aim off by (16 - 4 x difficulty) x 0.0075 (the vanilla mob_arrow).
        const double speed = 1.6;
        std::normal_distribution<double> gauss(0.0, 1.0);
        const double spread = 0.0075 * std::max(0, 16 - 4 * server.Config().difficulty);
        double vx = dx / len + gauss(rng) * spread, vy = (dy + flat * 0.2) / len + gauss(rng) * spread,
               vz = dz / len + gauss(rng) * spread;
        const double vlen = std::max(1e-6, std::sqrt(vx * vx + vy * vy + vz * vz));
        Mob* arrow = SpawnProjectile(projectile::Arrow, sx, sy, sz, vx / vlen * speed, vy / vlen * speed,
                                     vz / vlen * speed, m.id, false);
        if (arrow)
            for (Session* s : server.PlayersIn(dimension))
                s->PlaySound("Bow", sx, sy, sz);
    }

    void ActorManager::TickProjectile(Mob& m) {
        (void)m; // projectiles tick through TickShot
    }

    bool ActorManager::TickShot(Mob& m) {
        ChunkManager& world = World();
        const auto range = RangeOf(dimension);
        const auto blockAt = [&](int bx, int by, int bz) -> uint16_t {
            if (by < range.minY || by > range.MaxY() || !world.Peek({bx >> 4, bz >> 4}))
                return BlockRegistry::kAir;
            return world.GetBlock(bx, by, bz);
        };
        const std::vector<Session*> players = server.PlayersIn(dimension);

        const bool trident = m.shot == projectile::Trident;
        const bool arrow = m.shot == projectile::Arrow;
        const bool rocket = m.shot == projectile::Firework;
        const bool thrownPotion = m.shot == projectile::SplashPotion || m.shot == projectile::LingeringPotion;
        if (rocket && m.age >= std::max(1, m.rocketLifetime)) {
            Land(m, m.x, m.y, m.z, server.FindSession(m.owner));
            return true;
        }
        if (trident && !m.projectileOwner.empty()) {
            m.owner = 0;
            for (auto* player : players)
                if (player->StorageId() == m.projectileOwner) {
                    m.owner = player->Id();
                    break;
                }
        }
        const auto recover = [&](Session& player) {
            if (!m.canPickup)
                return false;
            ItemStack stack;
            if (m.carriedItem)
                stack = *m.carriedItem;
            else if (const auto* item = m.pickupItem
                                            ? BlockCatalog::Instance().ItemById(m.pickupItem)
                                            : BlockCatalog::Instance().ItemByName("minecraft:arrow")) {
                stack.networkId = item->networkId;
                stack.count = 1;
                stack.meta = m.pickupMeta;
            }
            if (stack.Empty() || server.HookItemPickup(player, stack) || player.Inventory().Give(stack) != 0)
                return false;
            player.SendInventory();
            for (auto* viewer : players)
                viewer->TakeItem(m.id, player.Id());
            return true;
        };
        const auto expire = [&]() {
            if (trident && m.canPickup && m.carriedItem)
                server.SpawnItem(*m.carriedItem, m.x, m.y, m.z, 0, 0.1, 0, 10, dimension);
            return true;
        };
        if (trident && m.loyalty > 0 && (m.returning || (m.stuck && m.burnTicks >= 5))) {
            Session* owner = server.FindSession(m.owner);
            if (owner && !owner->Dead() && !owner->Spectator() && owner->DimensionId() == dimension) {
                m.returning = true;
                m.stuck = false;
                const double dx = owner->X() - m.x, dy = owner->Y() - 0.6 - m.y, dz = owner->Z() - m.z;
                const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (distance < 1.0) {
                    if (!m.canPickup || recover(*owner))
                        return true;
                    m.vx = m.vy = m.vz = 0;
                    if (m.age > 1200)
                        return expire();
                    return false;
                }
                const double speed = std::min(distance, 0.7 + 0.35 * m.loyalty);
                m.vx = dx / distance * speed;
                m.vy = dy / distance * speed;
                m.vz = dz / distance * speed;
                m.x += m.vx;
                m.y += m.vy;
                m.z += m.vz;
                m.yaw = m.headYaw = static_cast<float>(std::atan2(-dx, dz) * 180 / kPi);
                m.pitch = static_cast<float>(-std::atan2(dy, std::hypot(dx, dz)) * 180 / kPi);
                return false;
            }
            if (m.returning) {
                // Keep the thrown item recoverable while its owner is disconnected.
                m.vx = m.vy = m.vz = 0;
                if (m.age > 1200)
                    return expire();
                return false;
            }
        }

        // An arrow in a block waits to be picked up, and falls again if the block goes.
        if (m.stuck) {
            if (!BlockSolid(blockAt(static_cast<int>(std::floor(m.x)), static_cast<int>(std::floor(m.y)),
                                    static_cast<int>(std::floor(m.z))))) {
                m.stuck = false;
                m.vx = m.vy = m.vz = 0;
            }
            if (m.stuck) {
                if (++m.burnTicks > 1200)
                    return expire();
                if (arrow && m.burnTicks >= 600 && m.pickupMeta) {
                    m.pickupMeta = 0;
                    if (const auto* plain = BlockCatalog::Instance().ItemByName("minecraft:arrow"))
                        m.pickupItem = plain->networkId;
                    for (auto* player : players)
                        player->MobData(m);
                }
                for (Session* s : players) {
                    if (s->Spectator() || s->Dead())
                        continue;
                    const double dx = s->X() - m.x, dy = (s->Y() - 0.9) - m.y, dz = s->Z() - m.z;
                    if (std::abs(dx) > 1.0 || std::abs(dz) > 1.0 || std::abs(dy) > 1.5)
                        continue;
                    if (trident && s->Id() != m.owner)
                        continue;
                    if (m.canPickup) {
                        if (recover(*s))
                            return true;
                    } else if (s->Creative()) {
                        for (auto* o : players)
                            o->TakeItem(m.id, s->Id());
                        return true;
                    }
                }
                return false;
            }
        }

        if (m.age > 1200)
            return expire();
        const double x0 = m.x, y0 = m.y, z0 = m.z;
        const double dx = m.vx, dy = m.vy, dz = m.vz;
        const double length = std::sqrt(dx * dx + dy * dy + dz * dz);

        // The first block along the segment, walked cell by cell.
        double blockT = 2.0;
        int hitFace = -1;
        if (length > 1e-9) {
            int cx = static_cast<int>(std::floor(x0)), cy = static_cast<int>(std::floor(y0)),
                cz = static_cast<int>(std::floor(z0));
            const int stepX = dx > 0 ? 1 : -1, stepY = dy > 0 ? 1 : -1, stepZ = dz > 0 ? 1 : -1;
            const auto boundary = [](double p, double d, int c, int step) {
                if (std::abs(d) < 1e-12)
                    return 1e30;
                const double edge = step > 0 ? c + 1.0 : static_cast<double>(c);
                return (edge - p) / d;
            };
            double tx = boundary(x0, dx, cx, stepX), ty = boundary(y0, dy, cy, stepY),
                   tz = boundary(z0, dz, cz, stepZ);
            const double ddx = std::abs(dx) < 1e-12 ? 1e30 : std::abs(1.0 / dx);
            const double ddy = std::abs(dy) < 1e-12 ? 1e30 : std::abs(1.0 / dy);
            const double ddz = std::abs(dz) < 1e-12 ? 1e30 : std::abs(1.0 / dz);
            double t = 0.0;
            int face = -1;
            for (int guard = 0; guard < 64 && t <= 1.0; guard++) {
                const uint16_t id = blockAt(cx, cy, cz);
                if (id != BlockRegistry::kAir && BlockSolid(id)) {
                    blockT = t;
                    hitFace = face;
                    break;
                }
                if (tx < ty && tx < tz) {
                    t = tx;
                    tx += ddx;
                    cx += stepX;
                    face = stepX > 0 ? 4 : 5;
                } else if (ty < tz) {
                    t = ty;
                    ty += ddy;
                    cy += stepY;
                    face = stepY > 0 ? 0 : 1;
                } else {
                    t = tz;
                    tz += ddz;
                    cz += stepZ;
                    face = stepZ > 0 ? 2 : 3;
                }
            }
        }

        // The first body along the segment, if it comes before the block.
        Session* hitPlayer = nullptr;
        Mob* hitMob = nullptr;
        double entityT = blockT;
        const double grow = 0.3;
        for (Session* s : players) {
            if (rocket || m.spent || s->Spectator() || s->Dead() ||
                std::ranges::find(m.pierced, s->Id()) != m.pierced.end())
                continue;
            if (s->Id() == m.owner && (m.age < 5 || trident))
                continue;
            const double feet = s->Y() - 1.62;
            const double t =
                SweepBox(x0, y0, z0, dx, dy, dz, s->X() - 0.3 - grow, feet - grow, s->Z() - 0.3 - grow,
                         s->X() + 0.3 + grow, feet + 1.8 + grow, s->Z() + 0.3 + grow);
            if (t >= 0 && t < entityT) {
                entityT = t;
                hitPlayer = s;
            }
        }
        for (Mob& o : mobs) {
            if (rocket || (m.shot == projectile::WindCharge && o.kind == actorkind::Crystal) || m.spent ||
                std::ranges::find(m.pierced, o.id) != m.pierced.end() || &o == &m ||
                (o.kind != actorkind::Mob && o.kind != actorkind::Crystal) || o.projectile || o.deathTime ||
                (o.id == m.owner && (m.age < 5 || m.shot == projectile::DragonFireball)) ||
                (m.shot == projectile::DragonFireball && o.kind == actorkind::Crystal))
                continue;
            if (std::abs(o.x - x0) > length + 4 || std::abs(o.z - z0) > length + 4)
                continue;
            const MobBody body = MobRegistry::Instance().BodyOf(o);
            const double hw = body.width * 0.5 + grow;
            const double t = SweepBox(x0, y0, z0, dx, dy, dz, o.x - hw, o.y - grow, o.z - hw, o.x + hw,
                                      o.y + body.height + grow, o.z + hw);
            if (t >= 0 && t < entityT) {
                entityT = t;
                hitMob = &o;
                hitPlayer = nullptr;
            }
        }

        const bool playerOwned = (m.owner && m.owner < 5'000'000) || !m.projectileOwner.empty();
        Session* shooter = playerOwned ? server.FindSession(m.owner) : nullptr;
        if (shooter && shooter->DimensionId() != dimension)
            shooter = nullptr;
        const Mob* shooterMob = m.owner >= 5'000'000 ? Find(m.owner) : nullptr;
        const std::string from = shooter      ? shooter->Name()
                                 : shooterMob ? std::string(shooterMob->def->id)
                                              : std::string();

        if (hitPlayer || hitMob) {
            const double hx = x0 + dx * entityT, hy = y0 + dy * entityT, hz = z0 + dz * entityT;
            const double horiz = std::max(1e-6, std::sqrt(dx * dx + dz * dz));
            if (arrow || trident) {
                const bool wet =
                    trident &&
                    (hitPlayer ? server.WetAt(dimension, hitPlayer->X(), hitPlayer->Y() - 1.62,
                                              hitPlayer->Y(), hitPlayer->Z())
                               : server.WetAt(dimension, hitMob->x, hitMob->y,
                                              hitMob->y + MobRegistry::Instance().BodyOf(*hitMob).height,
                                              hitMob->z));
                float damage = m.fixedDamage > 0
                                   ? m.fixedDamage
                                   : static_cast<float>(
                                         std::ceil(std::clamp(length * m.arrowDamage, 0.0, 2147483647.0)));
                if (trident)
                    damage = projectile_rules::TridentDamage(damage, m.impaling, wet);
                if (m.crit && m.fixedDamage <= 0)
                    damage += static_cast<float>(rng() % static_cast<unsigned>(damage / 2.0f + 2.0f));
                bool dealt = false;
                if (hitPlayer) {
                    if (!(playerOwned && hitPlayer->Id() != m.owner && !server.RuleValue("pvp")))
                        dealt = hitPlayer->Damage(damage, Session::DamageCause::Projectile, hx - dx / horiz,
                                                  hz - dz / horiz, from, shooter,
                                                  0.4f + 0.5f * static_cast<float>(m.punch),
                                                  (m.pierceRemaining > 0 || !m.pierced.empty()));
                    if (dealt && m.flame)
                        hitPlayer->SetOnFire(5);
                    if (dealt && arrow && !hitPlayer->Dead()) {
                        ApplyPotion(*hitPlayer, potions::ArrowPotion(m.pickupMeta), 0.125, 1.0, m.owner, hx,
                                    hz);
                    }
                } else if (!IsDragon(*hitMob) || !hitMob->sitting || trident) {
                    dealt = Hurt(*hitMob, damage, hx - dx / horiz, hz - dz / horiz, shooter,
                                 0.4f + 0.5f * static_cast<float>(m.punch));
                    if (dealt && m.flame && !hitMob->deathTime) {
                        hitMob->burning = true;
                        hitMob->burnTicks = std::max(hitMob->burnTicks, 100);
                    }
                    if (dealt && arrow && !hitMob->deathTime)
                        ApplyMobPotion(*hitMob, potions::ArrowPotion(m.pickupMeta), 0.125, 1.0, shooter, hx,
                                       hz);
                }
                if (trident) {
                    m.x = hx;
                    m.y = hy;
                    m.z = hz;
                    m.spent = true;
                    m.returning = m.loyalty > 0;
                    m.vx = -dx * 0.01;
                    m.vy = 0.1;
                    m.vz = -dz * 0.01;
                    m.kicked = true;
                    if (shooter)
                        shooter->PlaySound("BowHit", hx, hy, hz);
                    return false;
                }
                if (!dealt) {
                    m.x = hx - dx * 0.05;
                    m.y = hy - dy * 0.05;
                    m.z = hz - dz * 0.05;
                    m.vx *= -0.1;
                    m.vy *= -0.1;
                    m.vz *= -0.1;
                    m.kicked = true;
                    return false;
                }
                if (shooter)
                    shooter->PlaySound("BowHit", hx, hy, hz);
                if (m.pierceRemaining > 0) {
                    m.pierced.push_back(hitPlayer ? hitPlayer->Id() : hitMob->id);
                    --m.pierceRemaining;
                    m.x = hx + dx * 0.001;
                    m.y = hy + dy * 0.001;
                    m.z = hz + dz * 0.001;
                    return false;
                }
                return true;
            }
            if (m.shot == projectile::WindCharge || thrownPotion) {
                if (m.shot == projectile::WindCharge) {
                    if (hitPlayer && !(playerOwned && hitPlayer->Id() != m.owner && !server.RuleValue("pvp")))
                        hitPlayer->Damage(1.0f, Session::DamageCause::Projectile, hx - dx / horiz,
                                          hz - dz / horiz, from, shooter, 0.0f);
                    else if (hitMob)
                        Hurt(*hitMob, 1.0f, hx - dx / horiz, hz - dz / horiz, shooter, 0.0f);
                }
                Land(m, hx, hy, hz, shooter);
                return true;
            }
            // Thrown things knock back, and snowballs hurt blazes.
            const double push = m.shot == projectile::DragonFireball ? 0.0 : 0.4;
            if (!hitPlayer && hitMob->kind == actorkind::Crystal) {
                DestroyCrystal(*hitMob, shooter);
            } else if (!hitPlayer && IsDragon(*hitMob)) {
                // Thrown things bounce off the dragon.
            } else if (hitPlayer) {
                if (hitPlayer->GameMode() != 1 && push > 0.0 &&
                    !(playerOwned && hitPlayer->Id() != m.owner && !server.RuleValue("pvp")))
                    hitPlayer->SetVelocity(dx / horiz * push, 0.3, dz / horiz * push);
            } else {
                const float hurt =
                    m.shot == projectile::Snowball && std::string_view(hitMob->def->id) == "minecraft:blaze"
                        ? 3.0f
                        : 0.0f;
                if (hurt > 0)
                    Hurt(*hitMob, hurt, hx - dx / horiz, hz - dz / horiz, shooter);
                hitMob->vx += dx / horiz * push;
                hitMob->vz += dz / horiz * push;
                hitMob->vy = std::max(hitMob->vy, 0.3);
            }
            Land(m, hx, hy, hz, shooter);
            return true;
        }

        if (blockT <= 1.0) {
            const double hx = x0 + dx * blockT, hy = y0 + dy * blockT, hz = z0 + dz * blockT;
            if (arrow || trident) {
                // Stick a little way into the block, pointing the way it flew.
                m.x = hx + dx / std::max(length, 1e-6) * 0.05;
                m.y = hy + dy / std::max(length, 1e-6) * 0.05;
                m.z = hz + dz / std::max(length, 1e-6) * 0.05;
                m.goalX = dx / std::max(length, 1e-6);
                m.goalY = dy / std::max(length, 1e-6);
                m.goalZ = dz / std::max(length, 1e-6);
                m.vx = m.vy = m.vz = 0;
                m.stuck = true;
                m.crit = false;
                m.burnTicks = 0;
                (void)hitFace;
                for (Session* s : players) {
                    s->MoveMob(m);
                    s->MobMotion(m);
                    s->PlaySound("BowHit", hx, hy, hz);
                }
                m.lastX = static_cast<float>(m.x);
                m.lastY = static_cast<float>(m.y);
                m.lastZ = static_cast<float>(m.z);
                return false;
            }
            Land(m, hx - dx * 0.001, hy - dy * 0.001, hz - dz * 0.001, shooter);
            return true;
        }

        // Nothing in the way: fly on, slowed by the air or water, pulled down by gravity.
        m.x = x0 + dx;
        m.y = y0 + dy;
        m.z = z0 + dz;
        const bool water =
            BlockLiquid(blockAt(static_cast<int>(std::floor(m.x)), static_cast<int>(std::floor(m.y)),
                                static_cast<int>(std::floor(m.z))));
        // inertia / liquid_inertia and gravity of the vanilla projectile definitions.
        const bool wind = m.shot == projectile::WindCharge;
        const double drag = m.shot == projectile::EnderPearl || m.shot == projectile::DragonFireball ? 1.0
                            : rocket                                                                 ? 1.0
                            : wind  ? projectile_rules::WindLiquidInertia
                            : water ? (trident ? 0.99 : 0.6)
                                    : 0.99;
        const double gravity = trident ? projectile_rules::TridentGravity
                               : arrow || m.shot == projectile::XpBottle || thrownPotion  ? 0.05
                               : m.shot == projectile::EnderPearl                         ? 0.025
                               : (m.shot == projectile::DragonFireball || wind || rocket) ? 0.0
                                                                                          : 0.03;
        m.vx *= drag;
        m.vy *= drag;
        m.vz *= drag;
        m.vy -= gravity;
        const double flat = std::sqrt(m.vx * m.vx + m.vz * m.vz);
        m.yaw = m.headYaw = static_cast<float>(std::atan2(-m.vx, m.vz) * 180.0 / kPi);
        m.pitch = static_cast<float>(-std::atan2(m.vy, flat) * 180.0 / kPi);
        if (rocket && m.age >= m.rocketLifetime) {
            Land(m, m.x, m.y, m.z, shooter);
            return true;
        }
        if (m.y < range.minY - 64) {
            if (trident && m.loyalty > 0) {
                m.returning = true;
                return false;
            }
            return true;
        }
        return false;
    }

    bool ActorManager::ApplyPotion(Session& player, int meta, double durationScale, double instantScale,
                                   uint64_t owner, double x, double z) {
        if (player.Dead() || player.Spectator())
            return false;
        bool applied = false;
        Session* shooter = server.FindSession(owner);
        if (shooter && shooter->DimensionId() != dimension)
            shooter = nullptr;
        for (const auto& e : potions::kEffects)
            if (e.meta == meta) {
                if (owner && owner < 5'000'000 && owner != player.Id() && !server.RuleValue("pvp") &&
                    potions::Harmful(e.id))
                    continue;
                if (e.id == 6) {
                    const float amount = static_cast<float>(std::round((4 << e.amplifier) * instantScale));
                    if (amount > 0) {
                        player.Heal(amount);
                        applied = true;
                    }
                } else if (e.id == 7) {
                    const float amount = static_cast<float>(std::round((6 << e.amplifier) * instantScale));
                    if (amount > 0)
                        applied = player.Damage(amount, Session::DamageCause::Magic, x, z,
                                                shooter ? shooter->Name() : std::string(), shooter, 0.0f) ||
                                  applied;
                } else if (const int duration = potions::Duration(e, durationScale); duration > 0) {
                    player.AddEffect(e.id, e.amplifier, duration);
                    applied = true;
                }
            }
        return applied;
    }

    bool ActorManager::ApplyMobPotion(Mob& target, int meta, double durationScale, double instantScale,
                                      Session* shooter, double x, double z) {
        if (target.kind != actorkind::Mob || target.projectile || target.deathTime || IsDragon(target))
            return false;
        const std::string_view name = target.def->id;
        const bool undead = name.contains("zombie") || name.contains("skeleton") ||
                            name == "minecraft:husk" || name == "minecraft:drowned" ||
                            name == "minecraft:stray" || name == "minecraft:bogged" ||
                            name == "minecraft:phantom" || name == "minecraft:wither";
        const bool poisonImmune = undead || name == "minecraft:spider" || name == "minecraft:cave_spider";
        bool applied = false;
        for (const auto& e : potions::kEffects)
            if (e.meta == meta) {
                if (target.deathTime)
                    break;
                if (potions::Instant(e)) {
                    const bool heal = (e.id == 6) != undead;
                    const float amount =
                        static_cast<float>(std::round(((heal ? 4 : 6) << e.amplifier) * instantScale));
                    if (amount <= 0)
                        continue;
                    if (heal) {
                        target.health = std::min(target.maxHealth > 0 ? target.maxHealth : target.def->health,
                                                 target.health + amount);
                        applied = true;
                    } else
                        applied = Hurt(target, amount, x, z, shooter, 0.0f) || applied;
                } else if ((e.id == 10 && !undead) || (e.id == 19 && !poisonImmune) || e.id == 20) {
                    const int duration = potions::Duration(e, durationScale);
                    if (duration <= 0)
                        continue;
                    auto& status = target.status[e.id];
                    if (status.remaining &&
                        (status.amplifier > e.amplifier ||
                         (status.amplifier == e.amplifier && status.remaining > duration)))
                        continue;
                    status = {e.amplifier, duration, shooter ? shooter->Id() : 0};
                    applied = true;
                }
            }
        return applied;
    }

    void ActorManager::TickMobEffects(Mob& m) {
        for (auto it = m.status.begin(); it != m.status.end();) {
            const auto id = it->first;
            auto& e = it->second;
            const int interval = std::max(1, (id == 10   ? 50
                                              : id == 19 ? 25
                                                         : 40) >>
                                                 std::clamp(e.amplifier, 0, 6));
            if (e.remaining % interval == 0) {
                if (id == 10)
                    m.health = std::min(m.maxHealth > 0 ? m.maxHealth : m.def->health, m.health + 1);
                else if (id == 20 || (id == 19 && m.health > 1)) {
                    auto* owner = server.FindSession(e.owner);
                    if (owner && owner->DimensionId() != dimension)
                        owner = nullptr;
                    Hurt(m, id == 19 ? std::min(1.0f, m.health - 1) : 1.0f, m.x, m.z, owner, 0.0f);
                }
            }
            if (m.deathTime) {
                m.status.clear();
                return;
            }
            if (--e.remaining <= 0)
                it = m.status.erase(it);
            else
                ++it;
        }
    }

    // A thrown projectile breaks where it lands.
    void ActorManager::Land(Mob& m, double x, double y, double z, Session* shooter) {
        const std::vector<Session*> players = server.PlayersIn(dimension);
        // particle_on_hit: a snowball puffs, an egg cracks.
        if (m.shot == projectile::Snowball || m.shot == projectile::Egg) {
            const CatalogItem* egg =
                m.shot == projectile::Egg ? BlockCatalog::Instance().ItemByName("minecraft:egg") : nullptr;
            for (Session* s : players)
                for (int i = 0; i < 6; i++)
                    s->SendLevelEvent(m.shot == projectile::Snowball ? 16399 : 16398, x, y, z,
                                      egg ? (egg->networkId << 16) : 0);
        }
        switch (m.shot) {
        case projectile::Egg:
            if (rng() % 8 == 0) {
                const int chicks = rng() % 32 == 0 ? 4 : 1;
                for (int i = 0; i < chicks; i++)
                    if (Mob* chick = Spawn("minecraft:chicken", x, y, z, true))
                        chick->baby = true;
            }
            break;
        case projectile::EnderPearl:
            if (shooter && !shooter->Dead() && shooter->DimensionId() == dimension) {
                shooter->Teleport(x, y + 1.62, z);
                if (!shooter->Creative())
                    shooter->Damage(5.0f, Session::DamageCause::Fall, x, z);
                if (rng() % 20 == 0)
                    Spawn("minecraft:endermite", x, y, z, true);
                for (Session* s : players)
                    s->PlaySound("Teleport", x, y, z);
            }
            break;
        case projectile::DragonFireball:
            // A cloud of breath that spreads from 3 to 7 blocks over thirty seconds.
            BreathCloud(x, y, z, 3.0f, 600, 4.0f / 600.0f, m.owner);
            for (Session* s : players)
                s->SpawnParticle("minecraft:dragon_breath_fire", x, y, z);
            break;
        case projectile::WindCharge: {
            server.WindActivate(dimension, x, y, z);
            const bool pvp = server.RuleValue("pvp");
            Mob origin = m;
            origin.x = x;
            origin.y = y - 0.25;
            origin.z = z;
            for (auto* player : players) {
                if (player->Dead() || player->Spectator() ||
                    std::hypot(player->X() - x, player->Z() - z) > 2.4 ||
                    (m.owner < 5'000'000 && m.owner != player->Id() && !pvp))
                    continue;
                double resist = 0;
                for (const auto& a : player->Inventory().armor)
                    resist += KnockbackResistance(a.networkId);
                const auto impulse = projectile_rules::WindImpulse(
                    player->X() - x, player->Y() - y, player->Z() - z,
                    CanSee(origin, player->X(), player->Y(), player->Z()) ? 1.0 : 0.0, resist);
                if (impulse[0] || impulse[1] || impulse[2])
                    player->LaunchFromWind(impulse[0], impulse[1], impulse[2]);
            }
            for (auto& target : mobs) {
                if (target.kind != actorkind::Mob || target.deathTime || target.projectile ||
                    IsDragon(target) || std::hypot(target.x - x, target.z - z) > 2.4)
                    continue;
                const double ty = target.y + MobRegistry::Instance().BodyOf(target).height * 0.85;
                const auto impulse =
                    projectile_rules::WindImpulse(target.x - x, ty - y, target.z - z,
                                                  CanSee(origin, target.x, ty, target.z) ? 1.0 : 0.0, 0.0);
                if (impulse[0] || impulse[1] || impulse[2]) {
                    target.vx += impulse[0];
                    target.vy += impulse[1];
                    target.vz += impulse[2];
                    target.kicked = true;
                }
            }
            for (auto* player : players) {
                player->SpawnParticle("minecraft:wind_explosion_emitter", x, y, z);
                player->PlaySoundTo("wind_charge.burst", x, y, z, 1.0f, 1.0f);
            }
            break;
        }
        case projectile::Firework: {
            if (shooter && shooter->DimensionId() != dimension)
                shooter = nullptr;
            const fireworks::Spec spec{1, m.rocketStars};
            Mob origin = m;
            origin.x = x;
            origin.y = y - 0.2;
            origin.z = z;
            for (auto* player : players) {
                if (!player->Dead() && !player->Spectator() &&
                    (!(m.owner && m.owner < 5'000'000 && m.owner != player->Id()) ||
                     server.RuleValue("pvp"))) {
                    const double distance =
                        std::sqrt(std::pow(player->X() - x, 2) + std::pow(player->Y() - 0.6 - y, 2) +
                                  std::pow(player->Z() - z, 2));
                    const float amount = fireworks::Damage(spec, distance);
                    if (amount > 0 && CanSee(origin, player->X(), player->Y(), player->Z()))
                        player->Damage(amount, Session::DamageCause::Explosion, x, z,
                                       shooter ? shooter->Name() : std::string(), shooter, 0.0f);
                }
                player->MobEvent(m.id, 25, 0);
                player->PlaySoundTo("firework.blast", x, y, z, 1.0f, 1.0f);
            }
            ForNear(x, z, 5.0, [&](Mob& target) {
                if (target.kind != actorkind::Mob || target.deathTime || target.projectile)
                    return;
                const double ty = target.y + MobRegistry::Instance().BodyOf(target).height * 0.5;
                const float amount =
                    fireworks::Damage(spec, std::sqrt(std::pow(target.x - x, 2) + std::pow(ty - y, 2) +
                                                      std::pow(target.z - z, 2)));
                if (amount > 0 && CanSee(origin, target.x, ty, target.z))
                    Hurt(target, amount, x, z, shooter, 0.0f);
            });
            break;
        }
        case projectile::LingeringPotion: {
            if (std::ranges::any_of(potions::kEffects, [&](const auto& e) {
                    return e.meta == m.pickupMeta;
                })) {
                Cloud c;
                c.x = x;
                c.y = y;
                c.z = z;
                c.radius = potions::CloudInitialRadius;
                c.duration = potions::CloudWait + potions::CloudDuration;
                c.growth = -potions::CloudInitialRadius / potions::CloudDuration;
                c.owner = m.owner;
                c.potion = m.pickupMeta;
                clouds.push_back(std::move(c));
            }
            for (auto* player : players) {
                player->PlaySound("Glass", x, y, z);
                player->SendLevelEvent(2002, x, y, z, 0x385DC6);
            }
            break;
        }
        case projectile::SplashPotion: {
            Mob origin = m;
            origin.x = x;
            origin.y = y - 0.2;
            origin.z = z;
            for (auto* player : players) {
                if (player->Dead() || player->Spectator())
                    continue;
                const double dx = player->X() - x, dy = player->Y() - 0.6 - y, dz = player->Z() - z;
                const double scale = std::max(0.0, 1.0 - std::sqrt(dx * dx + dy * dy + dz * dz) / 4.0);
                if (scale <= 0 || !CanSee(origin, player->X(), player->Y(), player->Z()))
                    continue;
                ApplyPotion(*player, m.pickupMeta, scale * 0.75, scale, m.owner, x, z);
            }
            ForNear(x, z, 4.0, [&](Mob& target) {
                if (target.kind != actorkind::Mob || target.deathTime || target.projectile)
                    return;
                const double dy = target.y + MobRegistry::Instance().BodyOf(target).height * 0.5 - y;
                const double scale = std::max(
                    0.0,
                    1.0 - std::sqrt(std::pow(target.x - x, 2) + dy * dy + std::pow(target.z - z, 2)) / 4.0);
                if (scale > 0 && CanSee(origin, target.x, y + dy, target.z))
                    ApplyMobPotion(target, m.pickupMeta, scale * 0.75, scale, shooter, x, z);
            });
            for (auto* player : players) {
                player->PlaySound("Glass", x, y, z);
                player->SendLevelEvent(2002, x, y, z, 0x385DC6);
            }
            break;
        }
        case projectile::XpBottle:
            SpawnXpOrbs(x, y, z, 3 + static_cast<int>(rng() % 5) + static_cast<int>(rng() % 5));
            for (Session* s : players) {
                s->PlaySound("Glass", x, y, z);
                s->SendLevelEvent(2002, x, y, z, 0x385DC6); // the bottle's blue splash
            }
            break;
        default:
            break;
        }
    }
}
