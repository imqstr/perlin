#pragma once
#include "client/systems/player/component/CameraSteering.hpp"
#include "client/systems/player/component/ForwardPush.hpp"
#include "client/systems/player/component/Freezing.hpp"
#include "client/systems/player/component/InputTick.hpp"
#include "client/systems/player/component/JumpInput.hpp"
#include "client/systems/player/component/Look.hpp"
#include "client/systems/player/component/LookHeight.hpp"
#include "client/systems/player/component/NearbyMobs.hpp"
#include "client/systems/player/component/PreviousState.hpp"
#include "client/systems/player/component/SneakInput.hpp"
#include "client/systems/player/component/SneakSpeed.hpp"
#include "client/systems/player/component/SprintInput.hpp"
#include "client/systems/player/component/StickInput.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement {
    // Everything a player always has. Other components come and go.
    using MovingPlayer =
        entt::type_list<physics::State, PreviousState, StickInput, JumpInput, SneakInput, SprintInput,
                        ForwardPush, physics::MoveVector, SneakSpeed, CameraSteering, Look, LookHeight,
                        InputTick, NearbyMobs, Freezing, physics::Input, physics::Attributes>;

    template <class... Component> entt::entity spawn(entt::registry& actors, entt::type_list<Component...>) {
        const entt::entity actor = actors.create();
        (actors.emplace<Component>(actor), ...);
        return actor;
    }
}
