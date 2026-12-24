#pragma once
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Sneaking.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/java/ArmorPerks.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    void poseJava1122(
        JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, ReadWrite<BorderSide>, Maybe<Gliding>>
            walkers,
        Shared<JavaTerrain> terrain);

    void sitUpJava1201(Query<Has<Swimming>, Maybe<BoatPassenger, Immobile, Passenger>> swimmers,
                       Query<Has<Crawling>, Maybe<BoatPassenger, Immobile, Passenger>> crawlers,
                       Change<Swimming> swimming, Change<Crawling> crawling);
    void swimJava1201(JavaWalkers<Read<physics::State>, Maybe<Sprinting, Swimming, TravelsInWater>> walkers,
                      Shared<JavaTerrain> terrain, Change<Swimming> swimming);
    // Takes the highest pose that fits.
    void poseJava1201(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Read<ArmorPerks>,
                                  ReadWrite<BorderSide>, Maybe<Flying, Gliding, Spectator, Swimming>>
                          walkers,
                      Shared<JavaTerrain> terrain, Change<Crawling> crawling, Change<Sneaking> sneaking);
}
