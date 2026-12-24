#include "client/systems/player/system/java/LidPush.hpp"

#include "client/systems/player/component/java/Stride.hpp"
#include "client/systems/player/component/java/Vehicle.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"

namespace perlin::movement {
    void pushByLids(entt::registry& actors, entt::entity player, const MovementSystems& systems,
                    std::span<const physics::ShulkerLid> lids) {
        if (!systems.lidPush || actors.any_of<JavaVehicle, Spectator>(player)) {
            return;
        }
        const auto& state = actors.get<physics::State>(player);
        for (const auto& lid : lids) {
            if (const auto push = systems.lidPush(lid, physics::java189::Body(state))) {
                actors.emplace_or_replace<Stride>(player,
                                                  Stride{.from = {state.x, state.y, state.z},
                                                         .wanted = {(*push)[0], (*push)[1], (*push)[2]}});
                ecs::run(systems.carry, actors);
            }
        }
    }
}
