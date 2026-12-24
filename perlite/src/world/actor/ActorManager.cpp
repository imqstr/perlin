#include "world/actor/ActorManager.hpp"

#include "world/actor/access/Budget.hpp"
#include "world/actor/access/Grid.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Outbox.hpp"
#include "world/actor/access/Random.hpp"
#include "world/actor/access/Roster.hpp"
#include "world/actor/combat/Blasts.hpp"
#include "world/actor/component/Dying.hpp"
#include "world/actor/component/Shown.hpp"
#include "world/actor/projectile/Clouds.hpp"
#include "world/actor/spawn/NaturalSpawner.hpp"
#include "world/actor/system/ActorTick.hpp"
#include "world/actor/view/ActorPackets.hpp"

#include <array>
#include "world/actor/component/ActorId.hpp"

namespace perlin::server {
    using namespace actor;

    namespace {
        std::vector<Act> bound(std::span<const TurnSystem> systems, entt::registry& world) {
            std::vector<Act> out;
            out.reserve(systems.size());
            for (const auto system : systems) {
                out.push_back(system(world));
            }
            return out;
        }

        std::vector<entt::handle> handles(entt::registry& world, const std::vector<entt::entity>& list) {
            std::vector<entt::handle> out;
            out.reserve(list.size());
            eachOf(world, list, [&](entt::entity actor) {
                out.emplace_back(world, actor);
            });
            return out;
        }
    }

    ActorManager::ActorManager(ActorSurroundings& server, int dimension) : dimension(dimension) {
        auto& shared = world.ctx();
        shared.emplace<Level>(server, dimension);
        shared.emplace<Random>();
        shared.emplace<Budget>();
        shared.emplace<Roster>().nextId = firstActorId(dimension);
        shared.emplace<Grid>();
        shared.emplace<Outbox>();
        shared.emplace<Clouds>();
        shared.emplace<PendingBlasts>();
        shared.emplace<SpawnClock>();
        shared.emplace<TurnState>();
        turn = bound(actorTick().turn, world);
        itemTurn = bound(actorTick().items, world);
    }

    entt::handle ActorManager::Find(uint64_t id) {
        const auto actor = world.ctx().get<Roster>().find(id);
        return actor == entt::null ? entt::handle{} : entt::handle(world, actor);
    }

    bool ActorManager::Remove(uint64_t id) {
        const auto actor = Find(id);
        if (actor) {
            Spawn().remove(actor);
            return true;
        }
        return false;
    }

    size_t ActorManager::Count() const {
        return world.ctx().get<Roster>().byId.size();
    }

    std::vector<entt::handle> ActorManager::All() {
        return handles(world, world.ctx().get<Roster>().actors);
    }

    std::vector<entt::handle> ActorManager::Items() {
        return handles(world, world.ctx().get<Roster>().items);
    }

    void ActorManager::OnChunkReady(int chunkX, int chunkZ) {
        NaturalSpawner(world).populate(chunkX, chunkZ);
    }

    void ActorManager::takeTurns(const std::vector<Act>& systems, std::vector<entt::entity>& actors) {
        auto& state = world.ctx().get<TurnState>();
        eachOf(world, actors, [&](entt::entity actor) {
            state.over = false;
            for (const auto& act : systems) {
                act(actor);
                if (state.over || !world.valid(actor)) {
                    break;
                }
            }
        });
        std::erase_if(actors, [&](entt::entity actor) {
            return !world.valid(actor);
        });
    }

    void ActorManager::TickItems() {
        auto& level = world.ctx().get<Level>();
        level.beginTurns();
        takeTurns(itemTurn, world.ctx().get<Roster>().items);
        level.endTurns();
    }

    void ActorManager::Tick() {
        auto& level = world.ctx().get<Level>();
        const auto& tick = actorTick();
        level.beginTurns();
        ecs::run(tick.before, world);
        takeTurns(turn, world.ctx().get<Roster>().actors);
        ecs::run(tick.after, world);
        level.endTurns();
    }

    void ActorManager::Sync() {
        ecs::run(actorTick().sync, world);
    }

    void ActorManager::SyncNews() {
        ecs::run(actorTick().news, world);
    }

    void ActorManager::Show(Session& to) {
        const ActorPackets packets(world);
        const std::array viewer{&to};
        const auto& roster = world.ctx().get<Roster>();
        for (const auto* list : {&roster.items, &roster.actors}) {
            eachOf(world, *list, [&](entt::entity actor) {
                if (world.all_of<Shown>(actor) && !world.all_of<Dying>(actor)) {
                    packets.show(viewer, actor);
                }
            });
        }
    }

    void ActorManager::Hide(Session& to) {
        for (const auto [actor, shown, id] : world.view<const Shown, const ActorId>().each()) {
            to.HideItem(id.value);
        }
    }
}
