#pragma once
#include "client/systems/player/component/shared/Blind.hpp"
#include "client/systems/player/component/shared/ForwardPush.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/Hungry.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/SprintInput.hpp"
#include "client/systems/player/component/bedrock/SprintTap.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/bedrock/StickInput.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/java/SlowedByItem.hpp"
#include "client/systems/player/component/java/SprintTimer.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/Vehicle.hpp"
#include "network/java/JavaMovement.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void endLongJava189Sprint(Query<ReadWrite<SprintTimer>, ReadWrite<java::MovementAttribute>> timed,
                              Change<SprintTimer> timers, Change<Sprinting> sprinting);

    void ageJava189SprintTaps(Query<ReadWrite<SprintTap>, Maybe<SlowedByItem>> tapping,
                              Change<SprintTap> taps);
    void ageJava1201SprintTaps(Query<ReadWrite<SprintTap>, Read<SneakInput>, Maybe<SlowedByItem>> tapping,
                               Change<SprintTap> taps);

    template <class... More>
    using JavaSprinters = Query<Read<physics::State>, Read<StickInput>, Read<SprintInput>, Read<SneakInput>,
                                ReadWrite<ForwardPush>, ReadWrite<java::MovementAttribute>,
                                Maybe<Blind, Hungry, SlowedByItem, SprintTap, Sprinting, More...>>;

    void sprintJava189(JavaSprinters<> actors, Change<Sprinting> sprinting, Change<SprintTap> taps,
                       Change<SprintTimer> timers);
    void sprintJava1122(JavaSprinters<> actors, Change<Sprinting> sprinting, Change<SprintTap> taps);
    void sprintJava1201(JavaSprinters<Gliding, JavaVehicle, Swimming> actors, Shared<JavaTerrain> terrain,
                        Change<Sprinting> sprinting, Change<SprintTap> taps);

    // An attack that knocks its target back slows the attacker.
    void slowJavaAttacker(Query<ReadWrite<physics::State>> attackers, Change<Sprinting> sprinting,
                          Change<SprintTimer> timers);
}
