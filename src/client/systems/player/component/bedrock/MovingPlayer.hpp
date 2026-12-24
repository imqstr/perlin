#pragma once
#include "client/systems/player/component/bedrock/Body.hpp"
#include "client/systems/player/component/bedrock/CameraSteering.hpp"
#include "client/systems/player/component/bedrock/ClimbAbility.hpp"
#include "client/systems/player/EyeLevel.hpp"
#include "client/systems/player/component/bedrock/FlySpeed.hpp"
#include "client/systems/player/component/shared/ForwardPush.hpp"
#include "client/systems/player/component/bedrock/Freezing.hpp"
#include "client/systems/player/component/bedrock/InputTick.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/bedrock/Look.hpp"
#include "client/systems/player/component/bedrock/LookHeight.hpp"
#include "client/systems/player/component/bedrock/NearbyMobs.hpp"
#include "client/systems/player/component/shared/PreviousState.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/bedrock/SneakSpeed.hpp"
#include "client/systems/player/component/shared/SprintInput.hpp"
#include "client/systems/player/component/shared/StatusEffects.hpp"
#include "client/systems/player/component/shared/StickInput.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement {
    // Everything a player always has. Other components come and go.
    using MovingPlayer =
        entt::type_list<physics::State, PreviousState, StickInput, JumpInput, SneakInput, SprintInput,
                        ForwardPush, physics::MoveVector, SneakSpeed, CameraSteering, Look, LookHeight,
                        InputTick, NearbyMobs, Freezing, physics::Attributes, StatusEffects, FlySpeed,
                        ClimbAbility, SwimAmount, EyeLevel, LastRotation, physics::bds::MovementEffects,
                        physics::bds::RecoveryState>;

    template <class... Component> entt::entity spawn(entt::registry& actors, entt::type_list<Component...>) {
        const entt::entity actor = actors.create();
        (actors.emplace<Component>(actor), ...);
        return actor;
    }
}
