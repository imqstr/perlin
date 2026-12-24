#pragma once
#include "server/level/Push.hpp"
#include "world/actor/ActorManager.hpp"
#include "world/level/chunk/Chunk.hpp"

#include <array>
#include <memory>

namespace perlin::server {
    class ActorSurroundings;

    // The actors of every dimension.
    class ActorWorlds {
    public:
        explicit ActorWorlds(ActorSurroundings& surroundings);

        ActorManager& In(int dimension);
        // The dimension's actors that hold this id, or null.
        ActorManager* Owner(uint64_t id);
        Mob* Find(uint64_t id);
        size_t Count() const;
        void Shove(const Push& push);
        void SpawnExperience(int dimension, double x, double y, double z, int amount);

    private:
        std::array<std::unique_ptr<ActorManager>, kDimensionCount> worlds;
    };
}
