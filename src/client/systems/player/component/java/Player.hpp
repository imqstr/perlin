#pragma once
#include "client/systems/player/component/shared/ForwardPush.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/SprintInput.hpp"
#include "client/systems/player/component/bedrock/StickInput.hpp"
#include "client/systems/player/component/java/AirSpeed.hpp"
#include "client/systems/player/component/java/ArmorPerks.hpp"
#include "client/systems/player/component/java/AttachedRockets.hpp"
#include "client/systems/player/component/java/BorderSide.hpp"
#include "client/systems/player/component/java/FlightClimb.hpp"
#include "client/systems/player/component/java/FluidDepth.hpp"
#include "client/systems/player/component/java/FlySpeed.hpp"
#include "client/systems/player/component/java/Heading.hpp"
#include "client/systems/player/component/java/HorseJump.hpp"
#include "client/systems/player/component/java/LookPitch.hpp"
#include "client/systems/player/component/java/Stride.hpp"
#include "client/systems/player/component/java/TravelDrag.hpp"
#include "client/systems/player/component/java/WalkDistance.hpp"
#include "client/systems/player/component/java/Weight.hpp"
#include "network/java/JavaMovement.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement {
    // What a player of a Java session always has, next to the physics state.
    using JavaPlayer = entt::type_list<StickInput, JumpInput, SneakInput, SprintInput, ForwardPush,
                                       physics::MoveVector, LookPitch, Heading, java::MovementAttribute,
                                       FlySpeed, AirSpeed, ArmorPerks, AttachedRockets, HorseJump, FluidDepth,
                                       Weight, Stride, TravelDrag, FlightClimb, BorderSide, WalkDistance>;

    template <class... Component>
    void resetComponents(entt::registry& actors, entt::entity actor, entt::type_list<Component...>) {
        (actors.emplace_or_replace<Component>(actor), ...);
    }
}
