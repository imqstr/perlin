#pragma once
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/bedrock/StickInput.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/java/ArmorPerks.hpp"
#include "client/systems/player/component/java/Heading.hpp"
#include "client/systems/player/component/java/SlowedByItem.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    // Turns the stick into a move, slower for a player who sneaks.
    void
    readJava189Stick(JavaWalkers<Read<StickInput>, Read<SneakInput>, ReadWrite<physics::MoveVector>> walkers);
    // A low ceiling slows a player down like the sneak key.
    void readJava1201Stick(
        JavaWalkers<Read<physics::State>, Read<StickInput>, Read<SneakInput>, Read<ArmorPerks>,
                    ReadWrite<physics::MoveVector>, ReadWrite<BorderSide>, Maybe<Crawling, Flying, Swimming>>
            walkers,
        Shared<JavaTerrain> terrain);
    void slowJavaItemUse(JavaWalkers<ReadWrite<physics::MoveVector>, Has<SlowedByItem>> users);
    void dampJavaMove(JavaWalkers<ReadWrite<physics::MoveVector>> walkers);

    void faceJava189(JavaWalkers<Read<physics::State>, ReadWrite<Heading>> walkers);
    void faceJava1122(JavaWalkers<Read<physics::State>, ReadWrite<Heading>> walkers);
}
