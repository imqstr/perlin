#pragma once
#include <entt/entity/registry.hpp>

namespace perlin::movement {
    template <class Flag> void setFlag(entt::registry& actors, entt::entity actor, bool on) {
        if (on == actors.all_of<Flag>(actor)) {
            return;
        }
        if (on) {
            actors.emplace<Flag>(actor);
        } else {
            actors.remove<Flag>(actor);
        }
    }
}
