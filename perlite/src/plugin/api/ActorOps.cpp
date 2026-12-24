#include "plugin/api/Ops.hpp"

#include "network/session/Session.hpp"
#include "plugin/ActorApiPolicy.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/Dimensions.hpp"
#include "server/player/PlayerList.hpp"
#include "world/actor/component/Components.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/level/block/Blocks.hpp"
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
        // The numbers that plugins know the kinds of actors by.
        int KindOf(const entt::handle& actor) {
            return actor.all_of<actor::FallingBlock>()                     ? 1
                   : actor.all_of<actor::PrimedTnt>()                      ? 2
                   : actor.all_of<actor::ExperienceOrb>()                  ? 3
                   : actor.any_of<actor::Projectile, actor::FishingHook>() ? 4
                   : actor.all_of<actor::EndCrystal>()                     ? 5
                                                                           : 0;
        }
        abi::ServerActorState ActorState(const entt::handle& m, int dim) {
            const auto& velocity = m.get<actor::Velocity>();
            const auto& rotation = m.get<actor::Rotation>();
            const auto* name = m.try_get<actor::CustomName>();
            const auto* variant = m.try_get<actor::Variant>();
            const auto* color = m.try_get<actor::Color>();
            abi::ServerActorState r;
            r.entity = EntityOf(m, dim);
            r.vx = velocity.x;
            r.vy = velocity.y;
            r.vz = velocity.z;
            r.pitch = rotation.pitch;
            r.headYaw = rotation.headYaw;
            r.name = name ? name->text : std::string();
            r.persistent = m.all_of<actor::Persistent>();
            r.onGround = m.all_of<actor::OnGround>();
            r.variant = variant ? variant->value : -1;
            r.color = color ? color->value : -1;
            r.kind = KindOf(m);
            r.age = m.get<actor::Age>().ticks;
            return r;
        }
        bool LiveMob(const entt::handle& actor) {
            return actor && actor.all_of<actor::Creature>() && !actor.all_of<actor::Dying>() &&
                   actor.get<actor::Health>().current > 0;
        }
        struct Creature {
            ActorManager* owner = nullptr;
            entt::handle mob;
        };
        // A living mob, other than the dragon. Null for everything else.
        Creature FindCreature(ActorWorlds& actors, uint64_t id) {
            ActorManager* owner = actors.Owner(id);
            const auto m = owner ? owner->Find(id) : entt::handle{};
            if (!m || !m.all_of<actor::Creature>() || m.any_of<actor::Dying, actor::Dragon>())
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
            const actor::SpawnLook look{actorapi::Angle(r.yaw), r.pitch, r.baby, r.name};
            const auto mob = actors.In(dim).Spawn().mob(FullName(r.type), r.x, r.y, r.z, r.persistent, &look);
            return mob ? Result<uint64_t>(mob.get<actor::ActorId>().value) : Fail(Status::Failed);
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
                if (!(actor && actor->Dimension() == dim && !actor->Find(r.owner).all_of<actor::Dying>()) &&
                    !(player && player->InGame() && !player->Dead() && player->DimensionId() == dim))
                    return Fail(Status::NotFound);
            }
            using enum actor::ProjectileType;
            const auto type = static_cast<actor::ProjectileType>(r.kind);
            ItemStack ammunition;
            const ItemStack* item = nullptr;
            if (type == Firework || type == Trident) {
                const auto* def = BlockCatalog::Instance().ItemByName(
                    type == Firework ? "minecraft:firework_rocket" : "minecraft:trident");
                if (!def)
                    return Fail(Status::Unavailable);
                ammunition.networkId = def->networkId;
                ammunition.count = 1;
                item = &ammunition;
            }
            const auto m = actors.In(dim).Spawn().projectile(type, r.x, r.y, r.z, r.vx, r.vy, r.vz, r.owner,
                                                             r.pickup, item);
            return m ? Result<uint64_t>(m.get<actor::ActorId>().value) : Fail(Status::Failed);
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
                return actors.In(dim).Spawn().fallingBlock(r.x, r.y, r.z, block).get<actor::ActorId>().value;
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
                return actors.In(dim).Spawn().crystal(r.x, r.y, r.z, r.showBase).get<actor::ActorId>().value;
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
                    if (m.all_of<actor::Dying>() || m.get<actor::Health>().current <= 0)
                        continue;
                    if (r.radius > 0) {
                        const auto& at = m.get<actor::Position>();
                        const double dx = at.x - r.x, dy = at.y - r.y, dz = at.z - r.z;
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
                const auto m = manager ? manager->Find(r.entity) : entt::handle{};
                if (!m || m.all_of<actor::Dying>())
                    return Fail(Status::NotFound);
                return ActorState(m, manager->Dimension());
            });
        ops.Handle<Op::ServerActorPoseSet>([&](PluginCall&, const abi::ServerActorPose& r) -> Result<void> {
            auto* manager = actors.Owner(r.entity);
            const auto m = manager ? manager->Find(r.entity) : entt::handle{};
            if (!m || m.all_of<actor::Dying>())
                return Fail(Status::NotFound);
            if (!ActorPosition(manager->Dimension(), r.x, r.y, r.z) ||
                !actorapi::Rotation(r.yaw, r.pitch, r.headYaw))
                return Fail(Status::BadArguments);
            if (!ActorChunkLoaded(dimensions.Loaded(manager->Dimension()), r.x, r.z))
                return Fail(Status::Unavailable);
            m.get<actor::Position>() = {r.x, r.y, r.z};
            m.get<actor::Rotation>() = {actorapi::Angle(r.yaw), actorapi::Angle(r.headYaw), r.pitch};
            if (!r.keepVelocity)
                m.get<actor::Velocity>() = {};
            m.remove<actor::OnGround, actor::Goal, actor::Patience, actor::GroundPath, actor::PathDelay>();
            m.emplace_or_replace<actor::Pushed>();
            return {};
        });
        ops.Handle<Op::ServerActorAppearanceSet>(
            [&](PluginCall&, const abi::ServerActorAppearance& r) -> Result<void> {
                auto* manager = actors.Owner(r.entity);
                const auto m = manager ? manager->Find(r.entity) : entt::handle{};
                if (!LiveMob(m))
                    return Fail(Status::NotFound);
                if (!actorapi::Name(r.name))
                    return Fail(Status::BadArguments);
                if (r.name.empty())
                    m.remove<actor::CustomName>();
                else
                    m.emplace_or_replace<actor::CustomName>(r.name);
                if (m.all_of<actor::Baby>() != r.baby) {
                    m.remove<actor::Baby, actor::GrowthPaused>();
                    if (r.baby)
                        m.emplace<actor::Baby>();
                }
                if (r.persistent || m.any_of<actor::Dragon, actor::Tamed>())
                    m.emplace_or_replace<actor::Persistent>();
                else
                    m.remove<actor::Persistent>();
                return {};
            });
        ops.Handle<Op::ServerActorVitalsSet>(
            [&](PluginCall&, const abi::ServerActorVitalsSetRequest& r) -> Result<void> {
                auto* manager = actors.Owner(r.entity);
                const auto m = manager ? manager->Find(r.entity) : entt::handle{};
                if (!LiveMob(m))
                    return Fail(Status::NotFound);
                if (!actorapi::Vitals(r.health, r.maxHealth))
                    return Fail(Status::BadArguments);
                m.get<actor::Health>().max = r.maxHealth;
                if (r.health == 0) {
                    manager->Combat().die(m, nullptr);
                    return {};
                }
                m.get<actor::Health>().current = r.health;
                m.emplace_or_replace<actor::HealthChanged>();
                return {};
            });
        ops.Handle<Op::ServerActorTraitsGet>(
            [&](PluginCall&, const abi::ServerActorTraitsGetRequest& r) -> Result<abi::ServerActorTraits> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                const auto* damage = m.try_get<actor::AttackDamage>();
                return abi::ServerActorTraits{r.entity, !m.all_of<actor::NoAi>(),
                                              damage ? damage->amount : -1.f,
                                              m.all_of<actor::GrowthPaused>()};
            });
        ops.Handle<Op::ServerActorTraitsSet>(
            [&](PluginCall&, const abi::ServerActorTraits& r) -> Result<void> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                if (!std::isfinite(r.attackDamage) ||
                    (r.attackDamage != -1.f && (r.attackDamage < 0 || r.attackDamage > 2048)))
                    return Fail(Status::BadArguments);
                if (r.attackDamage >= 0)
                    m.emplace_or_replace<actor::AttackDamage>(r.attackDamage);
                else
                    m.remove<actor::AttackDamage>();
                if (r.growthPaused)
                    m.emplace_or_replace<actor::GrowthPaused>();
                else
                    m.remove<actor::GrowthPaused>();
                if (r.aiEnabled) {
                    m.remove<actor::NoAi>();
                } else {
                    m.emplace_or_replace<actor::NoAi>();
                    m.remove<actor::MoveOrder, actor::Goal, actor::GroundPath, actor::Target, actor::Fuse>();
                    auto& velocity = m.get<actor::Velocity>();
                    velocity.x = velocity.z = 0;
                }
                return {};
            });
        ops.Handle<Op::ServerActorNavigate>(
            [&](PluginCall&, const abi::ServerNavigationGoal& r) -> Result<void> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                if (!r.ticks) {
                    m.remove<actor::MoveOrder, actor::Goal, actor::GroundPath>();
                    return {};
                }
                const auto range = RangeOf(manager->Dimension());
                if (r.ticks > 1200 || !std::isfinite(r.speed) || r.speed < 0.1f || r.speed > 3.f ||
                    !actorapi::Position(r.x, r.y, r.z, range.minY, range.MaxY()))
                    return Fail(Status::BadArguments);
                if (m.all_of<actor::NoAi>())
                    return Fail(Status::Unavailable);
                m.emplace_or_replace<actor::MoveOrder>(r.x, r.y, r.z, r.speed, int(r.ticks));
                m.remove<actor::GroundPath, actor::PathDelay, actor::Target>();
                return {};
            });
        ops.Handle<Op::ServerActorNavigationGet>(
            [&](PluginCall&,
                const abi::ServerActorNavigationGetRequest& r) -> Result<abi::ServerNavigationGoal> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                const auto* order = m.try_get<actor::MoveOrder>();
                const auto goal = order ? *order : actor::MoveOrder{};
                return abi::ServerNavigationGoal{r.entity,  goal.x, goal.y, goal.z, uint32_t(goal.ticks),
                                                 goal.speed};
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
                if (id)
                    m.emplace_or_replace<actor::HeldItem>(id);
                else
                    m.remove<actor::HeldItem>();
                return {};
            });
        ops.Handle<Op::ServerActorHeldItemGet>(
            [&](PluginCall&,
                const abi::ServerActorHeldItemGetRequest& r) -> Result<abi::ServerActorHeldItemGetResponse> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                const auto* held = m.try_get<actor::HeldItem>();
                auto* item = held ? BlockCatalog::Instance().ItemById(held->networkId) : nullptr;
                return abi::ServerActorHeldItemGetResponse{item ? item->name : std::string()};
            });
        ops.Handle<Op::ServerActorEffectsGet>(
            [&](PluginCall&,
                const abi::ServerActorEffectsGetRequest& r) -> Result<abi::ServerActorEffectsGetResponse> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                abi::ServerActorEffectsGetResponse out;
                if (const auto* effects = m.try_get<actor::Effects>())
                    for (const auto& [id, e] : effects->active)
                        out.effects.push_back({static_cast<abi::EffectId>(id), e.amplifier, e.ticks});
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
                auto& active = m.get_or_emplace<actor::Effects>().active;
                if (!r.ticks)
                    active.erase(id);
                else
                    active[id] = {r.amplifier, r.ticks, 0};
                return {};
            });
        ops.Handle<Op::ServerActorEffectsClear>(
            [&](PluginCall&, const abi::ServerActorEffectsClearRequest& r) -> Result<void> {
                const auto [manager, m] = FindCreature(actors, r.entity);
                if (!m)
                    return Fail(Status::NotFound);
                m.remove<actor::Effects>();
                return {};
            });
    }
}
