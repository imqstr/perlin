#pragma once
#include "client/systems/player/component/Blind.hpp"
#include "client/systems/player/component/ForwardPush.hpp"
#include "client/systems/player/component/Hungry.hpp"
#include "client/systems/player/component/JavaSprint.hpp"
#include "client/systems/player/component/JavaTerrain.hpp"
#include "client/systems/player/component/JavaVehicle.hpp"
#include "client/systems/player/component/SneakInput.hpp"
#include "client/systems/player/component/SprintInput.hpp"
#include "client/systems/player/component/Sprinting.hpp"
#include "network/java/JavaMovement.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    using JavaSprinters =
        Query<Read<physics::State>, Read<physics::java189::Controls>, Read<SprintInput>, Read<SneakInput>,
              ReadWrite<ForwardPush>, ReadWrite<JavaSprint>, ReadWrite<java::MovementAttribute>,
              Maybe<Blind, Hungry, JavaVehicle, Sprinting>>;

    void sprintJava189(JavaSprinters actors, Change<Sprinting> sprinting);
    void sprintJava1122(JavaSprinters actors, Change<Sprinting> sprinting);
    void sprintJava1201(JavaSprinters actors, Shared<JavaTerrain> terrain, Change<Sprinting> sprinting);
}
