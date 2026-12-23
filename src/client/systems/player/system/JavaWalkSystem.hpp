#pragma once
#include "client/systems/player/component/ArmorPerks.hpp"
#include "client/systems/player/component/AttachedRockets.hpp"
#include "client/systems/player/component/BoatPassenger.hpp"
#include "client/systems/player/component/Crawling.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/Immobile.hpp"
#include "client/systems/player/component/JavaTerrain.hpp"
#include "client/systems/player/component/LookPitch.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/Sneaking.hpp"
#include "client/systems/player/component/StatusEffects.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    template <class... More>
    using JavaWalkers = Query<ReadWrite<physics::State>, Read<physics::java189::Controls>, More...,
                              Without<BoatPassenger, Immobile, Passenger>>;

    void walkJava189(JavaWalkers<> walkers, Shared<JavaTerrain> terrain);
    void walkJava1122(JavaWalkers<Read<LookPitch>, Read<StatusEffects>, Maybe<Gliding>> walkers,
                      Shared<JavaTerrain> terrain);
    void walkJava1201(JavaWalkers<Read<LookPitch>, Read<StatusEffects>, Read<ArmorPerks>,
                                  Maybe<Crawling, Gliding, Swimming>>
                          walkers,
                      Shared<JavaTerrain> terrain, Change<Gliding> gliding, Change<Swimming> swimming,
                      Change<Crawling> crawling, Change<Sneaking> sneaking);

    void boostGliders(Query<ReadWrite<physics::State>, Read<LookPitch>, Read<AttachedRockets>,
                            Without<BoatPassenger, Immobile, Passenger>>
                          gliders);
}
