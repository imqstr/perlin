#include "server/level/ActorWorlds.hpp"

#include "world/actor/access/Body.hpp"
#include "world/actor/access/Standing.hpp"

#include <algorithm>

namespace perlin::server {
    ActorWorlds::ActorWorlds(ActorSurroundings& surroundings) {
        for (int d = 0; d < kDimensionCount; d++)
            worlds[static_cast<size_t>(d)] = std::make_unique<ActorManager>(surroundings, d);
    }

    ActorManager* ActorWorlds::Owner(uint64_t id) {
        const auto it = std::ranges::find_if(worlds, [id](const auto& world) {
            return static_cast<bool>(world->Find(id));
        });
        return it == worlds.end() ? nullptr : it->get();
    }

    entt::handle ActorWorlds::Find(uint64_t id) {
        ActorManager* owner = Owner(id);
        return owner ? owner->Find(id) : entt::handle{};
    }

    size_t ActorWorlds::Count() const {
        size_t count = 0;
        for (const auto& world : worlds)
            count += world->Count();
        return count;
    }

    void ActorWorlds::Shove(const Push& push) {
        const auto move = [&](const entt::handle& actor, double width, double height) {
            auto& at = actor.get<actor::Position>();
            if (push.Touches(at.x, at.y, at.z, width, height))
                at = {at.x + push.by[0], at.y + push.by[1], at.z + push.by[2]};
        };
        ActorManager& world = In(push.dimension);
        for (const auto& mob : world.All())
            if (mob.all_of<actor::Creature>() && !mob.all_of<actor::Dying>()) {
                const actor::Body body = actor::bodyOf(world.World(), mob);
                move(mob, body.width, body.height);
            }
        for (const auto& item : world.Items())
            move(item, actor::kItemWidth, actor::kItemWidth);
    }
}
