#include "client/systems/player/system/UprightSystem.hpp"

#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "client/systems/player/component/Upright.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement {
    void markUpright(entt::registry& actors) {
        actors.clear<Upright>();
        const auto free =
            actors.view<const physics::State>(entt::exclude<Flying, Gliding, Passenger, Swimming>);
        for (const auto [actor, state] : free.each()) {
            if (!state.spinAttack) {
                actors.emplace<Upright>(actor);
            }
        }
    }
}
