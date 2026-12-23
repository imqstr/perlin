#include "client/systems/player/correction/Replay.hpp"

namespace perlin::movement {
    void applyMotion(physics::State& state, const std::optional<std::array<double, 3>>& motion) {
        if (!motion) {
            return;
        }
        state.vx = (*motion)[0];
        state.vy = (*motion)[1];
        state.vz = (*motion)[2];
    }

    void applyTeleport(physics::State& state, const std::optional<session::ServerMotion>& teleport) {
        if (!teleport) {
            return;
        }
        state.x = teleport->pos[0];
        state.y = teleport->pos[1];
        state.z = teleport->pos[2];
        state.vx = state.vy = state.vz = 0;
        state.onGround = teleport->onGround;
        state.hasTeleported = teleport->filterTravel;
        state.hasBox = false;
    }

    physics::State replay(PredictedTicks& history, size_t first, physics::State state,
                          const physics::World& world) {
        for (size_t i = first; i < history.ticks.size(); ++i) {
            PredictedTick& tick = history.ticks[i];
            tick.before = state;
            state.yaw = tick.yaw;
            applyTeleport(state, tick.teleport);
            applyMotion(state, tick.motion);
            if (tick.simulated) {
                physics::Step(state, tick.input, tick.attributes, world);
            } else {
                state.vx = state.vy = state.vz = 0;
            }
            tick.after = state;
        }
        return state;
    }
}
