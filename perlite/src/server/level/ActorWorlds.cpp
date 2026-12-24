#include "server/level/ActorWorlds.hpp"

#include "world/actor/mob/MobRegistry.hpp"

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

    void ActorWorlds::Shove(const Push& push) {
        ActorManager& world = In(push.dimension);
        for (const Mob& there : world.All()) {
            const MobBody body = MobRegistry::Instance().BodyOf(there);
            if (there.deathTime > 0 || !push.Touches(there.x, there.y, there.z, body.width, body.height))
                continue;
            Mob& m = *world.Find(there.id);
            m.x += push.by[0];
            m.y += push.by[1];
            m.z += push.by[2];
            world.Moved(m);
        }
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
