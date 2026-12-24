#include "client/systems/player/system/java/PoseSystem.hpp"

#include "world/movement/java/1.12.2/Physics.hpp"
#include "world/movement/java/1.20.1/Physics.hpp"

namespace perlin::movement {
    namespace {
        constexpr float kStanding = 1.8f, kCrouching = 1.5f, kLying = 0.6f;
    }

    void poseJava1122(
        JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, ReadWrite<BorderSide>, Maybe<Gliding>>
            walkers,
        Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, sneak, side] : walkers.each()) {
            physics::java1122::ResizePose(state, terrain->around(state, side), sneak.held, false,
                                          walkers.has<Gliding>(actor));
        }
    }

    void sitUpJava1201(Query<Has<Swimming>, Maybe<BoatPassenger, Immobile, Passenger>> swimmers,
                       Query<Has<Crawling>, Maybe<BoatPassenger, Immobile, Passenger>> crawlers,
                       Change<Swimming> swimming, Change<Crawling> crawling) {
        for (const auto [actor] : swimmers.each()) {
            if (swimmers.hasAny<BoatPassenger, Immobile, Passenger>(actor)) {
                swimming.remove(actor);
            }
        }
        for (const auto [actor] : crawlers.each()) {
            if (crawlers.hasAny<BoatPassenger, Immobile, Passenger>(actor)) {
                crawling.remove(actor);
            }
        }
    }

    void swimJava1201(JavaWalkers<Read<physics::State>, Maybe<Sprinting, Swimming, TravelsInWater>> walkers,
                      Shared<JavaTerrain> terrain, Change<Swimming> swimming) {
        for (const auto [actor, state] : walkers.each()) {
            const auto submerged = [&] {
                return terrain->blockAt(state.x, state.y, state.z).fluid == 1 &&
                       physics::java1201::Underwater(state, terrain->cells);
            };
            swimming.set(actor, walkers.has<Sprinting, TravelsInWater>(actor) &&
                                    (walkers.has<Swimming>(actor) || submerged()));
        }
    }

    void poseJava1201(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Read<ArmorPerks>,
                                  ReadWrite<BorderSide>, Maybe<Flying, Gliding, Spectator, Swimming>>
                          walkers,
                      Shared<JavaTerrain> terrain, Change<Crawling> crawling, Change<Sneaking> sneaking) {
        for (const auto [actor, state, sneak, armor, side] : walkers.each()) {
            const auto around = terrain->around(state, side);
            const physics::java1201::PlayerWorld world(around, state, sneak.held, armor.leatherBoots);
            auto body = physics::java189::Body(state);
            const auto fits = [&](float height) {
                return physics::java1201::FitsPose(world, body, height);
            };
            const bool lies = walkers.hasAny<Gliding, Swimming>(actor);
            if (fits(kLying)) {
                float height = lies                                        ? kLying
                               : sneak.held && !walkers.has<Flying>(actor) ? kCrouching
                                                                           : kStanding;
                if (!walkers.has<Spectator>(actor) && height > kLying && !fits(height)) {
                    height = height > kCrouching && fits(kCrouching) ? kCrouching : kLying;
                }
                body.y1 = body.y0 + height;
                state.collisionHeight = height;
                state.box = body;
                state.hasBox = true;
            }
            crawling.set(actor, state.collisionHeight == kLying && !lies);
            sneaking.set(actor, state.collisionHeight == kCrouching);
        }
    }
}
