#include "server/level/ActorWorlds.hpp"

#include <algorithm>

namespace perlin::server {
    ActorWorlds::ActorWorlds(ActorSurroundings& surroundings) {
        for (int d = 0; d < kDimensionCount; d++)
            worlds[static_cast<size_t>(d)] = std::make_unique<ActorManager>(surroundings, d);
    }

    ActorManager& ActorWorlds::In(int dimension) {
        return *worlds[static_cast<size_t>(std::clamp(dimension, 0, kDimensionCount - 1))];
    }

    ActorManager* ActorWorlds::Owner(uint64_t id) {
        const auto it = std::ranges::find_if(worlds, [id](const auto& world) {
            return world->Find(id) != nullptr;
        });
        return it == worlds.end() ? nullptr : it->get();
    }

    Mob* ActorWorlds::Find(uint64_t id) {
        ActorManager* owner = Owner(id);
        return owner ? owner->Find(id) : nullptr;
    }

    size_t ActorWorlds::Count() const {
        size_t count = 0;
        for (const auto& world : worlds)
            count += world->Count();
        return count;
    }

    void ActorWorlds::SpawnExperience(int dimension, double x, double y, double z, int amount) {
        if (amount > 0)
            In(dimension).SpawnXpOrbs(x, y, z, amount);
    }
}
