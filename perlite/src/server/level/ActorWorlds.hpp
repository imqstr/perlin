#pragma once
#include "server/level/Push.hpp"
#include "world/actor/ActorManager.hpp"
#include "world/level/chunk/Chunk.hpp"

#include <array>
#include <memory>

namespace perlin::server {
    struct ActorSurroundings;

    // The actors of every dimension.
    class ActorWorlds {
    public:
        explicit ActorWorlds(ActorSurroundings& surroundings);

        ActorManager& In(int dimension) {
            return *worlds[static_cast<size_t>(dimension)];
        }
        // The dimension's actors that hold this id, or null.
        ActorManager* Owner(uint64_t id);
        entt::handle Find(uint64_t id);
        size_t Count() const;
        // Moves the mobs and items in its way.
        void Shove(const Push& push);

    private:
        std::array<std::unique_ptr<ActorManager>, kDimensionCount> worlds;
    };
}
