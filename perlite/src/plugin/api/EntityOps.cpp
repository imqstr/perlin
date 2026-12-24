#include "plugin/api/Ops.hpp"

#include "plugin/ActorApiPolicy.hpp"
#include "server/level/ActorWorlds.hpp"
#include "world/actor/combat/Blasts.hpp"
#include "world/actor/component/Components.hpp"
#include "world/level/chunk/Chunk.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server::api {
    using abi::Op;

    void AddEntityOps(Ops& ops, ActorWorlds& actors) {
        ops.Handle<Op::EntitySpawn>([&](PluginCall&, const abi::EntitySpawnRequest& r) -> Result<uint64_t> {
            const auto range = RangeOf(kOverworld);
            if (!actorapi::Position(r.x, r.y, r.z, range.minY, range.MaxY()) || r.type.empty() ||
                r.type.size() > 160)
                return Fail(Status::BadArguments);
            const auto m = actors.In(kOverworld).Spawn().mob(FullName(r.type), r.x, r.y, r.z);
            if (!m)
                return Fail(Status::BadArguments);
            if (r.baby)
                m.emplace<actor::Baby>();
            return m.get<actor::ActorId>().value;
        });
        ops.Handle<Op::EntityList>(
            [&](PluginCall&, const abi::EntityListRequest& r) -> Result<abi::EntityListResponse> {
                abi::EntityListResponse out;
                const std::string type = r.type.empty() ? std::string() : FullName(r.type);
                for (const auto& m : actors.In(kOverworld).All()) {
                    if (m.all_of<actor::Dying>())
                        continue;
                    const abi::ServerEntity e = EntityOf(m);
                    if (!type.empty() && e.type != type)
                        continue;
                    if (r.radius > 0) {
                        const auto& at = m.get<actor::Position>();
                        const double dx = at.x - r.x, dy = at.y - r.y, dz = at.z - r.z;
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
            if (!manager)
                return Fail(Status::NotFound);
            const auto target = manager->Find(r.entity);
            const auto& at = target.get<actor::Position>();
            return manager->Combat().hurt(target, {r.amount, at.x, at.z, nullptr, 0.0f});
        });
        ops.Handle<Op::EntityTeleport>([&](PluginCall&, const abi::EntityTeleportRequest& r) -> Result<void> {
            ActorManager* manager = actors.Owner(r.entity);
            if (!manager)
                return Fail(Status::NotFound);
            const auto range = RangeOf(manager->Dimension());
            if (!actorapi::Position(r.x, r.y, r.z, range.minY, range.MaxY()))
                return Fail(Status::BadArguments);
            const auto m = manager->Find(r.entity);
            m.get<actor::Position>() = {r.x, r.y, r.z};
            m.get<actor::Velocity>() = {};
            m.remove<actor::OnGround, actor::Goal, actor::GroundPath>();
            m.emplace_or_replace<actor::Pushed>();
            return {};
        });
        ops.Handle<Op::EntitySetVelocity>(
            [&](PluginCall&, const abi::EntitySetVelocityRequest& r) -> Result<void> {
                const auto m = actors.Find(r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                if (!actorapi::Velocity(r.x, r.y, r.z))
                    return Fail(Status::BadArguments);
                m.get<actor::Velocity>() = {r.x, r.y, r.z};
                m.emplace_or_replace<actor::Pushed>();
                return {};
            });
        ops.Handle<Op::EntityInfo>(
            [&](PluginCall&, const abi::EntityInfoRequest& r) -> Result<abi::ServerEntity> {
                auto* manager = actors.Owner(r.entity);
                if (!manager)
                    return Fail(Status::NotFound);
                return EntityOf(manager->Find(r.entity), manager->Dimension());
            });
        ops.Handle<Op::EntitySetHealth>(
            [&](PluginCall&, const abi::EntitySetHealthRequest& r) -> Result<void> {
                ActorManager* owner = actors.Owner(r.entity);
                const auto m = owner ? owner->Find(r.entity) : entt::handle{};
                if (!m || m.all_of<actor::Dying>())
                    return Fail(Status::NotFound);
                if (!std::isfinite(r.health))
                    return Fail(Status::BadArguments);
                if (r.health <= 0) {
                    owner->Combat().die(m, nullptr);
                    return {};
                }
                auto& health = m.get<actor::Health>();
                health.current = std::min(r.health, health.max);
                m.emplace_or_replace<actor::HealthChanged>();
                return {};
            });
        ops.Handle<Op::Explode>([&](PluginCall&, const abi::ExplodeRequest& r) -> Result<void> {
            if (r.dimension != abi::Dimension::Overworld)
                return Fail(Status::Unavailable);
            if (!std::isfinite(r.power) || r.power <= 0 || r.power > 32)
                return Fail(Status::BadArguments);
            actor::Blasts(actors.In(kOverworld).World()).explode(r.x, r.y, r.z, r.power, 0, r.breakBlocks);
            return {};
        });
    }
}
