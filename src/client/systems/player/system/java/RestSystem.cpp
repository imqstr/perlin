#include "client/systems/player/system/java/RestSystem.hpp"

#include "world/movement/java/1.12.2/Physics.hpp"

namespace perlin::movement {
    void keepStill(Query<ReadWrite<physics::State>, Has<Immobile>> actors, Change<Sprinting> sprinting) {
        for (const auto [actor, state] : actors.each()) {
            state.vx = state.vy = state.vz = 0;
            sprinting.remove(actor);
        }
    }

    void lieDownJava1122(Query<ReadWrite<physics::State>, Has<Asleep>> sleepers,
                         Shared<JavaTerrain> terrain) {
        for (const auto [actor, state] : sleepers.each()) {
            physics::java1122::ResizePose(state, *terrain->blocks, false, true, false);
        }
    }
}
