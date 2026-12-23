#include "client/systems/player/system/JavaWalkSystem.hpp"

#include "world/movement/java/1.12.2/Physics.hpp"
#include "world/movement/java/1.20.1/Physics.hpp"

#include <cmath>

namespace perlin::movement {
    void walkJava189(JavaWalkers<> walkers, Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, controls] : walkers.each()) {
            physics::java189::Tick(state, controls, terrain->around(state));
        }
    }

    void walkJava1122(JavaWalkers<Read<LookPitch>, Read<StatusEffects>, Maybe<Gliding>> walkers,
                      Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, controls, pitch, effects] : walkers.each()) {
            const double startX = state.x, startZ = state.z;
            physics::java1122::Tick(state, controls, terrain->around(state), pitch.degrees,
                                    walkers.has<Gliding>(actor), effects.levitation);
            // The sweep attack compares the distance of one tick with the walking speed.
            state.javaPreviousWalkDistance = state.javaWalkDistance;
            if (!(controls.sneak && state.onGround)) {
                state.javaWalkDistance +=
                    static_cast<float>(std::hypot(state.x - startX, state.z - startZ) * 0.6);
            }
        }
    }

    void walkJava1201(JavaWalkers<Read<LookPitch>, Read<StatusEffects>, Read<ArmorPerks>,
                                  Maybe<Crawling, Gliding, Swimming>>
                          walkers,
                      Shared<JavaTerrain> terrain, Change<Gliding> gliding, Change<Swimming> swimming,
                      Change<Crawling> crawling, Change<Sneaking> sneaking) {
        for (const auto [actor, state, controls, pitch, effects, armor] : walkers.each()) {
            state.swimming = walkers.has<Swimming>(actor);
            state.crawling = walkers.has<Crawling>(actor);
        }
        swimming.clear();
        crawling.clear();
        for (const auto [actor, state, controls, pitch, effects, armor] : walkers.each()) {
            const physics::java1201::TravelInput travel{
                .pitch = pitch.degrees,
                .glide = walkers.has<Gliding>(actor),
                .slowFalling = effects.slowFalling,
                .dolphinsGrace = effects.dolphinsGrace,
                .ultraWarm = terrain->ultraWarm,
                .leatherBoots = armor.leatherBoots,
                .soulSpeed = armor.soulSpeed,
                .swiftSneak = armor.swiftSneak,
                .minimumY = terrain->bottomY,
                .levitation = effects.levitation,
            };
            physics::java1201::Tick(state, controls, travel, terrain->around(state));
            gliding.set(actor, state.gliding);
            swimming.set(actor, state.swimming);
            crawling.set(actor, state.crawling);
            sneaking.set(actor, state.collisionHeight == 1.5f);
        }
    }

    void boostGliders(Query<ReadWrite<physics::State>, Read<LookPitch>, Read<AttachedRockets>,
                            Without<BoatPassenger, Immobile, Passenger>>
                          gliders) {
        for (const auto [actor, state, pitch, rockets] : gliders.each()) {
            physics::java1122::BoostAttachedRockets(state, pitch.degrees, rockets.count);
        }
    }
}
