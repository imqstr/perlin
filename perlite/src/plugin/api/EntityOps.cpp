#include "plugin/api/Ops.hpp"

#include "network/session/Session.hpp"
#include "plugin/ActorApiPolicy.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/player/PlayerList.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server::api {
    using abi::Op;

    void AddEntityOps(Ops& ops, ActorWorlds& actors, const PlayerList& players) {
        ops.Handle<Op::EntitySpawn>([&](PluginCall&, const abi::EntitySpawnRequest& r) -> Result<uint64_t> {
            const auto range = RangeOf(kOverworld);
            if (!actorapi::Position(r.x, r.y, r.z, range.minY, range.MaxY()) || r.type.empty() ||
                r.type.size() > 160)
                return Fail(Status::BadArguments);
            Mob* m = actors.In(kOverworld).Spawn(FullName(r.type), r.x, r.y, r.z, true);
            if (!m)
                return Fail(Status::BadArguments);
            if (r.baby) {
                m->baby = true;
                for (Session* s : players.In(kOverworld))
                    s->MobData(*m);
            }
            return m->id;
        });
        ops.Handle<Op::EntityList>(
            [&](PluginCall&, const abi::EntityListRequest& r) -> Result<abi::EntityListResponse> {
                abi::EntityListResponse out;
                const std::string type = r.type.empty() ? std::string() : FullName(r.type);
                for (const Mob& m : actors.In(kOverworld).All()) {
                    if (m.deathTime > 0)
                        continue;
                    const abi::ServerEntity e = EntityOf(m);
                    if (!type.empty() && e.type != type)
                        continue;
                    if (r.radius > 0) {
                        const double dx = m.x - r.x, dy = m.y - r.y, dz = m.z - r.z;
                        if (dx * dx + dy * dy + dz * dz > r.radius * r.radius)
                            continue;
                    }
                    out.entities.push_back(e);
                    if (out.entities.size() >= 4096)
                        break;
                }
                return out;
            });
        ops.Handle<Op::EntityRemove>([&](PluginCall&, const abi::EntityRemoveRequest& r) -> Result<void> {
            ActorManager* owner = actors.Owner(r.entity);
            if (!owner || !owner->Remove(r.entity))
                return Fail(Status::NotFound);
            return {};
        });
        ops.Handle<Op::EntityDamage>([&](PluginCall&, const abi::EntityDamageRequest& r) -> Result<bool> {
            if (!std::isfinite(r.amount) || r.amount < 0)
                return Fail(Status::BadArguments);
            auto* manager = actors.Owner(r.entity);
            if (!manager || !manager->Find(r.entity))
                return Fail(Status::NotFound);
            return manager->Damage(r.entity, r.amount);
        });
        ops.Handle<Op::EntityTeleport>([&](PluginCall&, const abi::EntityTeleportRequest& r) -> Result<void> {
            Mob* m = actors.Find(r.entity);
            if (!m)
                return Fail(Status::NotFound);
            const auto range = RangeOf(actors.Owner(r.entity)->Dimension());
            if (!actorapi::Position(r.x, r.y, r.z, range.minY, range.MaxY()))
                return Fail(Status::BadArguments);
            m->x = r.x;
            m->y = r.y;
            m->z = r.z;
            m->vx = m->vy = m->vz = 0;
            m->onGround = false;
            m->hasGoal = false;
            m->groundPath.clear();
            m->pathIndex = 0;
            actors.Owner(m->id)->Moved(*m);
            return {};
        });
        ops.Handle<Op::EntitySetVelocity>(
            [&](PluginCall&, const abi::EntitySetVelocityRequest& r) -> Result<void> {
                Mob* m = actors.Find(r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                if (!actorapi::Velocity(r.x, r.y, r.z))
                    return Fail(Status::BadArguments);
                m->vx = r.x;
                m->vy = r.y;
                m->vz = r.z;
                actors.Owner(m->id)->Moved(*m);
                return {};
            });
        ops.Handle<Op::EntityInfo>(
            [&](PluginCall&, const abi::EntityInfoRequest& r) -> Result<abi::ServerEntity> {
                auto* manager = actors.Owner(r.entity);
                const Mob* m = manager ? manager->Find(r.entity) : nullptr;
                if (!m)
                    return Fail(Status::NotFound);
                return EntityOf(*m, manager->Dimension());
            });
        ops.Handle<Op::EntitySetHealth>(
            [&](PluginCall&, const abi::EntitySetHealthRequest& r) -> Result<void> {
                ActorManager* owner = actors.Owner(r.entity);
                Mob* m = owner ? owner->Find(r.entity) : nullptr;
                if (!m || m->deathTime > 0)
                    return Fail(Status::NotFound);
                if (!std::isfinite(r.health))
                    return Fail(Status::BadArguments);
                if (r.health <= 0) {
                    owner->Kill(r.entity);
                    return {};
                }
                m->health = std::min(r.health, m->maxHealth > 0 ? m->maxHealth : m->def->health);
                for (Session* s : players.In(owner->Dimension()))
                    s->MobHealth(*m);
                return {};
            });
        ops.Handle<Op::Explode>([&](PluginCall&, const abi::ExplodeRequest& r) -> Result<void> {
            if (r.dimension != abi::Dimension::Overworld)
                return Fail(Status::Unavailable);
            if (!std::isfinite(r.power) || r.power <= 0 || r.power > 32)
                return Fail(Status::BadArguments);
            actors.In(kOverworld).Explosion(r.x, r.y, r.z, r.power, 0, r.breakBlocks);
            return {};
        });
    }
}
