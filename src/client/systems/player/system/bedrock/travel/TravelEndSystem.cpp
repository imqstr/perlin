#include "client/systems/player/system/bedrock/travel/TravelEndSystem.hpp"

namespace perlin::movement {
    void rememberRotation(
        Query<Read<physics::State>, Read<Look>, ReadWrite<LastRotation>, Has<Simulated>> actors) {
        for (const auto [actor, state, look, last] : actors.each()) {
            last.rotation = {.pitch = -look.pitch, .yaw = state.yaw};
        }
    }

    void releaseTeleported(Query<Has<HeldByTeleport, Simulated>> actors, Change<HeldByTeleport> held) {
        for (const auto [actor] : actors.each()) {
            held.remove(actor);
        }
    }

    void endTravel(Change<Travelling> travelling, Change<WaterTravel> water, Change<LavaTravel> lava,
                   Change<GlideTravel> glide, Change<FlightTravel> flight, Change<WalkTravel> walk,
                   Change<JumpRequest> jumps, Change<MoveRequest> moves, Change<MoveSweep> sweeps,
                   Change<BounceGravity> bounces, Change<ClimbsWall> climbers, Change<InsideBlocks> inside) {
        travelling.clear();
        water.clear();
        lava.clear();
        glide.clear();
        flight.clear();
        walk.clear();
        jumps.clear();
        moves.clear();
        sweeps.clear();
        bounces.clear();
        climbers.clear();
        inside.clear();
    }
}
