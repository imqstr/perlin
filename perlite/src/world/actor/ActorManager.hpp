#pragma once
#include "world/actor/BlockShape.hpp"
#include "world/actor/Turn.hpp"
#include "world/actor/combat/Combat.hpp"
#include "world/actor/spawn/Spawner.hpp"

#include <cstdint>
#include <entt/entity/handle.hpp>
#include <entt/entity/registry.hpp>
#include <vector>

namespace perlin::server {
    struct ActorSurroundings;
    class Session;

    // Owns the actors of one dimension. What they are is in their components and what they do in the
    // systems of actor/system/ActorTick.cpp; outside, an actor is known by its id.
    class ActorManager {
    public:
        ActorManager(ActorSurroundings& server, int dimension);
        ActorManager(const ActorManager&) = delete;
        ActorManager& operator=(const ActorManager&) = delete;

        entt::registry& World() {
            return world;
        }
        int Dimension() const {
            return dimension;
        }
        actor::Spawner Spawn() {
            return actor::Spawner(world);
        }
        actor::Combat Combat() {
            return actor::Combat(world);
        }

        // An invalid handle when there is no such actor. Dropped items have no id that others may use.
        entt::handle Find(uint64_t id);
        bool Remove(uint64_t id);
        size_t Count() const;
        // The actors, and the dropped items, in the order they appeared.
        std::vector<entt::handle> All();
        std::vector<entt::handle> Items();

        void OnChunkReady(int chunkX, int chunkZ);
        void TickItems();
        void Tick();
        // Tells the players of the dimension what changed.
        void Sync();
        // Only what packets did between two ticks: who appeared, was hit, taken or removed.
        void SyncNews();
        // For a player who comes into the dimension or leaves it.
        void Show(Session& to);
        void Hide(Session& to);

    private:
        void takeTurns(const std::vector<actor::Act>& systems, std::vector<entt::entity>& actors);

        entt::registry world;
        int dimension = 0;
        std::vector<actor::Act> turn, itemTurn;
    };
}
