#pragma once
#include "client/systems/player/component/bedrock/ClimbAbility.hpp"
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/bedrock/Creative.hpp"
#include "client/systems/player/component/bedrock/FlySpeed.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/shared/Immobile.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/bedrock/Look.hpp"
#include "client/systems/player/component/bedrock/LookHeight.hpp"
#include "client/systems/player/component/bedrock/MovementScale.hpp"
#include "client/systems/player/component/bedrock/NoClip.hpp"
#include "client/systems/player/component/bedrock/RiptideRequest.hpp"
#include "client/systems/player/component/bedrock/ScaffoldingContact.hpp"
#include "client/systems/player/component/bedrock/SeeksSpace.hpp"
#include "client/systems/player/component/bedrock/Simulated.hpp"
#include "client/systems/player/component/bedrock/Snapshot.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/bedrock/SpinAttack.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/bedrock/StartingEffects.hpp"
#include "client/systems/player/component/shared/StatusEffects.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/bedrock/Tempted.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "client/systems/player/component/bedrock/Weightless.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    // What the player and the server decided about one tick, before it moves.
    using Orders = Snapshot<physics::MoveVector, physics::Attributes, StatusEffects, FlySpeed, ClimbAbility,
                            JumpInput, SneakInput, Look, LookHeight, StartingEffects, ScaffoldingContact,
                            RiptideRequest, SpinTargets, MovementScale, Gliding, Simulated, Immobile,
                            Sprinting, Swimming, Crawling, ForcedSneak, Flying, WasFlying, NoClip, Creative,
                            HeadInWater, Weightless, Tempted, SeeksSpace>;
}
