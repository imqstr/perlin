#include "client/systems/player/system/PistonPushSystem.hpp"

namespace perlin::movement {
    void pushByPistons(Query<ReadWrite<physics::State>, Without<JavaVehicle, Spectator>> actors,
                       Shared<JavaTerrain> terrain, Shared<MovingBlocks> moving) {
        for (const auto [actor, state] : actors.each()) {
            physics::java1201::PushPlayer(state, *terrain->blocks, moving->blocks);
        }
    }
}
