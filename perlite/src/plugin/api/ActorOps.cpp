#include "plugin/api/Ops.hpp"

#include "network/session/Session.hpp"
#include "plugin/ActorApiPolicy.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/Dimensions.hpp"
#include "server/player/PlayerList.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server::api {
    using abi::Op;

    namespace {
        bool ActorPosition(int dim, double x, double y, double z) {
            const auto range = RangeOf(dim);
            return actorapi::Position(x, y, z, range.minY, range.MaxY());
        }
        bool ActorChunkLoaded(ChunkManager* world, double x, double z) {
            return world &&
                   world->Peek({static_cast<int>(std::floor(x)) >> 4, static_cast<int>(std::floor(z)) >> 4});
        }
        abi::ServerActorState ActorState(const Mob& m, int dim) {
            abi::ServerActorState r;
            r.entity = EntityOf(m, dim);
            r.vx = m.vx;
            r.vy = m.vy;
            r.vz = m.vz;
            r.pitch = m.pitch;
            r.headYaw = m.headYaw;
            r.name = m.customName;
            r.persistent = m.persistent;
            r.onGround = m.onGround;
            r.variant = m.variant;
            r.color = m.color;
            r.kind = m.kind;
            r.age = m.age;
            return r;
        }
        bool IsLiveMob(const Mob* m) {
            return m && m->kind == actorkind::Mob && !m->projectile && !m->deathTime && m->health > 0;
        }
        struct Creature {
            ActorManager* owner = nullptr;
            Mob* mob = nullptr;
        };
        // A living mob, other than the dragon. Null for everything else.
        Creature FindCreature(ActorWorlds& actors, uint64_t id) {
            ActorManager* owner = actors.Owner(id);
            Mob* m = owner ? owner->Find(id) : nullptr;
            if (!m || !m->def || m->deathTime || m->projectile || m->kind != actorkind::Mob || m->dragon)
                return {};
            return {owner, m};
        }
    }

    void AddActorOps(Ops& ops, ActorWorlds& actors, const PlayerList& players, const Dimensions& dimensions) {
        ops.Handle<Op::ServerActorTypes>([&](PluginCall&) -> Result<abi::ServerActorTypesResponse> {
            abi::ServerActorTypesResponse out;
            for (const auto& type : MobRegistry::Instance().All())
                out.types.emplace_back(type.def.id);
            std::ranges::sort(out.types);
            out.types.erase(std::unique(out.types.begin(), out.types.end()), out.types.end());
            return out;
        });
        ops.Handle<Op::ServerActorSpawn>([&](PluginCall&, const abi::ServerSpawnSpec& r) -> Result<uint64_t> {
            if (!dimensions.Valid(static_cast<int>(r.dimension)) || r.type.empty() || r.type.size() > 160 ||
                !actorapi::Name(r.type) || !actorapi::Name(r.name) ||
                !actorapi::Rotation(r.yaw, r.pitch, r.yaw))
                return Fail(Status::BadArguments);
            const int dim = static_cast<int>(r.dimension);
            if (!ActorPosition(dim, r.x, r.y, r.z) || !FindMob(FullName(r.type).c_str()))
                return Fail(Status::BadArguments);
            if (!ActorChunkLoaded(dimensions.Loaded(dim), r.x, r.z))
                return Fail(Status::Unavailable);
            const ActorManager::SpawnAppearance appearance{actorapi::Angle(r.yaw), r.pitch, r.baby, r.name};
            auto* mob = actors.In(dim).Spawn(FullName(r.type), r.x, r.y, r.z, r.persistent, &appearance);
            return mob ? Result<uint64_t>(mob->id) : Fail(Status::Failed);
        });
        ops.Handle<Op::ServerProjectileSpawn>([&](PluginCall&,
                                                  const abi::ServerProjectileSpec& r) -> Result<uint64_t> {
            if (!dimensions.Valid(static_cast<int>(r.dimension)) ||
                !actorapi::Projectile(static_cast<int>(r.kind)) || !actorapi::Velocity(r.vx, r.vy, r.vz))
                return Fail(Status::BadArguments);
            const int dim = static_cast<int>(r.dimension);
            if (!ActorPosition(dim, r.x, r.y, r.z))
                return Fail(Status::BadArguments);
            if (!ActorChunkLoaded(dimensions.Loaded(dim), r.x, r.z))
                return Fail(Status::Unavailable);
            if (r.owner) {
                auto* actor = actors.Owner(r.owner);
                auto* player = players.Find(r.owner);
                if (!(actor && actor->Dimension() == dim && actor->Find(r.owner) &&
                      !actor->Find(r.owner)->deathTime) &&
                    !(player && player->InGame() && !player->Dead() && player->DimensionId() == dim))
                    return Fail(Status::NotFound);
            }
            const int type = static_cast<int>(r.kind);
            const bool pickup = r.pickup && (type == projectile::Arrow || type == projectile::Trident);
            ItemStack ammunition;
            const ItemStack* item = nullptr;
            if (type == projectile::Firework || type == projectile::Trident) {
                const auto* def = BlockCatalog::Instance().ItemByName(
                    type == projectile::Firework ? "minecraft:firework_rocket" : "minecraft:trident");
                if (!def)
                    return Fail(Status::Unavailable);
                ammunition.networkId = def->networkId;
                ammunition.count = 1;
                item = &ammunition;
            }
            auto* m =
                actors.In(dim).SpawnProjectile(type, r.x, r.y, r.z, r.vx, r.vy, r.vz, r.owner, pickup, item);
            return m ? Result<uint64_t>(m->id) : Fail(Status::Failed);
        });
        ops.Handle<Op::ServerFallingBlockSpawn>(
            [&](PluginCall&, const abi::ServerFallingBlockSpawnRequest& r) -> Result<uint64_t> {
                if (!dimensions.Valid(static_cast<int>(r.dimension)) || r.block.empty() ||
                    r.block.size() > 160 || !actorapi::Name(r.block))
                    return Fail(Status::BadArguments);
                const int dim = static_cast<int>(r.dimension);
                const auto name = FullName(r.block);
                if (!ActorPosition(dim, r.x, r.y, r.z) || !BlockCatalog::Instance().Knows(name))
                    return Fail(Status::BadArguments);
                const uint16_t block = BlockCatalog::Instance().DefaultBlock(name);
                if (!block || BlockLiquid(block))
                    return Fail(Status::BadArguments);
                if (!ActorChunkLoaded(dimensions.Loaded(dim), r.x, r.z))
                    return Fail(Status::Unavailable);
                auto* m = actors.In(dim).SpawnFallingBlock(r.x, r.y, r.z, block);
                return m ? Result<uint64_t>(m->id) : Fail(Status::Failed);
            });
        ops.Handle<Op::ServerCrystalSpawn>(
            [&](PluginCall&, const abi::ServerCrystalSpawnRequest& r) -> Result<uint64_t> {
                if (!dimensions.Valid(static_cast<int>(r.dimension)))
                    return Fail(Status::BadArguments);
                const int dim = static_cast<int>(r.dimension);
                if (!ActorPosition(dim, r.x, r.y, r.z))
                    return Fail(Status::BadArguments);
                if (!ActorChunkLoaded(dimensions.Loaded(dim), r.x, r.z))
                    return Fail(Status::Unavailable);
                auto* m = actors.In(dim).SpawnCrystal(r.x, r.y, r.z, r.showBase);
                return m ? Result<uint64_t>(m->id) : Fail(Status::Failed);
            });
        ops.Handle<Op::ServerActorQuery>(
            [&](PluginCall&, const abi::ServerActorQueryRequest& r) -> Result<abi::ServerActorQueryResponse> {
                if (!dimensions.Valid(static_cast<int>(r.dimension)) || !std::isfinite(r.x) ||
                    !std::isfinite(r.y) || !std::isfinite(r.z) || !std::isfinite(r.radius) || r.radius < 0 ||
                    r.radius > 30000000 || r.limit < 1 || r.limit > 1024 || r.type.size() > 160 ||
                    !actorapi::Name(r.type))
                    return Fail(Status::BadArguments);
                const int dim = static_cast<int>(r.dimension);
                abi::ServerActorQueryResponse out;
                const std::string type = r.type.empty() ? std::string{} : FullName(r.type);
                for (const auto& m : actors.In(dim).All()) {
                    if (m.deathTime || m.health <= 0 || !m.def)
                        continue;
                    if (r.radius > 0) {
                        const double dx = m.x - r.x, dy = m.y - r.y, dz = m.z - r.z;
                        if (dx * dx + dy * dy + dz * dz > r.radius * r.radius)
                            continue;
                    }
                    auto state = ActorState(m, dim);
                    if (!type.empty() && state.entity.type != type)
                        continue;
                    out.actors.push_back(std::move(state));
                    if (out.actors.size() >= r.limit)
                        break;
                }
                return out;
            });
        ops.Handle<Op::ServerActorGet>(
            [&](PluginCall&, const abi::ServerActorGetRequest& r) -> Result<abi::ServerActorState> {
                auto* manager = actors.Owner(r.entity);
                auto* m = manager ? manager->Find(r.entity) : nullptr;
                if (!m || m->deathTime || !m->def)
                    return Fail(Status::NotFound);
                return ActorState(*m, manager->Dimension());
            });
        ops.Handle<Op::ServerActorPoseSet>([&](PluginCall&, const abi::ServerActorPose& r) -> Result<void> {
            auto* manager = actors.Owner(r.entity);
            auto* m = manager ? manager->Find(r.entity) : nullptr;
            if (!m || m->deathTime)
                return Fail(Status::NotFound);
            if (!ActorPosition(manager->Dimension(), r.x, r.y, r.z) ||
                !actorapi::Rotation(r.yaw, r.pitch, r.headYaw))
                return Fail(Status::BadArguments);
            if (!ActorChunkLoaded(dimensions.Loaded(manager->Dimension()), r.x, r.z))
                return Fail(Status::Unavailable);
            m->x = r.x;
            m->y = r.y;
            m->z = r.z;
            m->yaw = actorapi::Angle(r.yaw);
            m->headYaw = actorapi::Angle(r.headYaw);
            m->pitch = r.pitch;
            if (!r.keepVelocity)
                m->vx = m->vy = m->vz = 0;
            m->onGround = false;
            m->hasGoal = false;
            m->goalTicks = 0;
            m->groundPath.clear();
            m->pathIndex = 0;
            m->pathRetryAge = 0;
            manager->Moved(*m);
            return {};
        });
        ops.Handle<Op::ServerActorAppearanceSet>(
            [&](PluginCall&, const abi::ServerActorAppearance& r) -> Result<void> {
                auto* manager = actors.Owner(r.entity);
                auto* m = manager ? manager->Find(r.entity) : nullptr;
                if (!IsLiveMob(m))
                    return Fail(Status::NotFound);
                if (!actorapi::Name(r.name))
                    return Fail(Status::BadArguments);
                m->customName = r.name;
                if (m->baby != r.baby) {
                    m->baby = r.baby;
                    m->growTicks = -1;
                    m->growthPaused = false;
                }
                m->persistent = r.persistent || m->dragon || !m->tameOwner.empty();
                manager->RefreshMetadata(*m);
                return {};
            });
        ops.Handle<Op::ServerActorVitalsSet>(
            [&](PluginCall&, const abi::ServerActorVitalsSetRequest& r) -> Result<void> {
                auto* manager = actors.Owner(r.entity);
                auto* m = manager ? manager->Find(r.entity) : nullptr;
                if (!IsLiveMob(m))
                    return Fail(Status::NotFound);
                if (!actorapi::Vitals(r.health, r.maxHealth))
                    return Fail(Status::BadArguments);
                m->maxHealth = r.maxHealth;
                if (r.health == 0) {
                    manager->Kill(r.entity);
                    return {};
                }
                m->health = r.health;
                for (auto* s : players.In(manager->Dimension()))
                    s->MobHealth(*m);
                return {};
            });
        ops.Handle<Op::ServerActorTraitsGet>(
            [&](PluginCall&, const abi::ServerActorTraitsGetRequest& r) -> Result<abi::ServerActorTraits> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                return abi::ServerActorTraits{m->id, m->apiAiEnabled, m->damage, m->growthPaused};
            });
        ops.Handle<Op::ServerActorTraitsSet>(
            [&](PluginCall&, const abi::ServerActorTraits& r) -> Result<void> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                if (!std::isfinite(r.attackDamage) ||
                    (r.attackDamage != -1.f && (r.attackDamage < 0 || r.attackDamage > 2048)))
                    return Fail(Status::BadArguments);
                m->apiAiEnabled = r.aiEnabled;
                m->damage = r.attackDamage;
                m->growthPaused = r.growthPaused;
                if (!r.aiEnabled) {
                    m->apiNavigationTicks = 0;
                    m->hasGoal = false;
                    m->target = 0;
                    m->angry = false;
                    m->groundPath.clear();
                    m->pathIndex = 0;
                    m->vx = m->vz = 0;
                    m->fuse = -1;
                }
                for (auto* player : players.In(manager->Dimension()))
                    player->MobData(*m);
                return {};
            });
        ops.Handle<Op::ServerActorNavigate>(
            [&](PluginCall&, const abi::ServerNavigationGoal& r) -> Result<void> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                if (!r.ticks) {
                    m->apiNavigationTicks = 0;
                    m->hasGoal = false;
                    m->groundPath.clear();
                    m->pathIndex = 0;
                    return {};
                }
                const auto range = RangeOf(manager->Dimension());
                if (r.ticks > 1200 || !std::isfinite(r.speed) || r.speed < 0.1f || r.speed > 3.f ||
                    !actorapi::Position(r.x, r.y, r.z, range.minY, range.MaxY()))
                    return Fail(Status::BadArguments);
                if (!m->apiAiEnabled)
                    return Fail(Status::Unavailable);
                m->apiNavigationTicks = int(r.ticks);
                m->apiGoalX = r.x;
                m->apiGoalY = r.y;
                m->apiGoalZ = r.z;
                m->apiNavigationSpeed = r.speed;
                m->groundPath.clear();
                m->pathIndex = 0;
                m->pathRetryAge = 0;
                m->target = 0;
                return {};
            });
        ops.Handle<Op::ServerActorNavigationGet>(
            [&](PluginCall&,
                const abi::ServerActorNavigationGetRequest& r) -> Result<abi::ServerNavigationGoal> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                return abi::ServerNavigationGoal{r.entity,
                                                 m->apiGoalX,
                                                 m->apiGoalY,
                                                 m->apiGoalZ,
                                                 uint32_t(std::max(0, m->apiNavigationTicks)),
                                                 m->apiNavigationSpeed};
            });
        ops.Handle<Op::ServerActorHeldItemSet>(
            [&](PluginCall&, const abi::ServerActorHeldItemSetRequest& r) -> Result<void> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                if (!actorapi::Name(r.item))
                    return Fail(Status::BadArguments);
                int16_t id = 0;
                if (!r.item.empty()) {
                    auto* item = BlockCatalog::Instance().ItemByName(FullName(r.item));
                    if (!item)
                        return Fail(Status::NotFound);
                    id = item->networkId;
                }
                m->held = id;
                for (auto* player : players.In(manager->Dimension()))
                    player->MobHeldItem(*m);
                return {};
            });
        ops.Handle<Op::ServerActorHeldItemGet>(
            [&](PluginCall&,
                const abi::ServerActorHeldItemGetRequest& r) -> Result<abi::ServerActorHeldItemGetResponse> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                auto* item = m->held ? BlockCatalog::Instance().ItemById(m->held) : nullptr;
                return abi::ServerActorHeldItemGetResponse{item ? item->name : std::string()};
            });
        ops.Handle<Op::ServerActorEffectsGet>(
            [&](PluginCall&,
                const abi::ServerActorEffectsGetRequest& r) -> Result<abi::ServerActorEffectsGetResponse> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                abi::ServerActorEffectsGetResponse out;
                for (const auto& [id, e] : m->status)
                    out.effects.push_back({static_cast<abi::EffectId>(id), e.amplifier, e.remaining});
                std::ranges::sort(out.effects, {}, &abi::ServerMobStatus::effect);
                return out;
            });
        ops.Handle<Op::ServerActorEffectSet>(
            [&](PluginCall&, const abi::ServerActorEffectSetRequest& r) -> Result<void> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                const int id = int(r.effect);
                if ((id != 10 && id != 19 && id != 20) || r.amplifier < 0 || r.amplifier > 6 || r.ticks < 0 ||
                    r.ticks > 1200000)
                    return Fail(Status::BadArguments);
                if (!r.ticks)
                    m->status.erase(id);
                else
                    m->status[id] = {r.amplifier, r.ticks, 0};
                return {};
            });
        ops.Handle<Op::ServerActorEffectsClear>(
            [&](PluginCall&, const abi::ServerActorEffectsClearRequest& r) -> Result<void> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                m->status.clear();
                return {};
            });
    }
}
