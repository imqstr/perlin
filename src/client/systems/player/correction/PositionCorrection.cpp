#include "client/systems/player/correction/PositionCorrection.hpp"

#include "client/systems/player/MotionReplay.hpp"
#include "world/movement/PowderSnow.hpp"

#include <algorithm>

namespace perlin::movement {
    bool agrees(const physics::State& predicted, const session::ServerMotion& server) {
        constexpr float kTolerance = 1.0e-5f;
        const auto squaredError = [](double theirs, double ours) {
            const float d = static_cast<float>(theirs) - static_cast<float>(ours);
            return d * d;
        };
        const float positionError =
            (squaredError(server.pos[1], predicted.y) + squaredError(server.pos[0], predicted.x)) +
            squaredError(server.pos[2], predicted.z);
        const float velocityError = (squaredError(server.velocity[1], predicted.vy) +
                                     squaredError(server.velocity[0], predicted.vx)) +
                                    squaredError(server.velocity[2], predicted.vz);
        return !(positionError > kTolerance) && !(velocityError > kTolerance) &&
               predicted.onGround == server.onGround;
    }

    void place(physics::State& predicted, const session::ServerMotion& server) {
        predicted.x = server.pos[0];
        predicted.y = server.pos[1];
        predicted.z = server.pos[2];
        predicted.vx = server.velocity[0];
        predicted.vy = server.velocity[1];
        predicted.vz = server.velocity[2];
        predicted.onGround = server.onGround;
    }

    size_t correctMotion(PredictedTicks& history, UpcomingUpdates& upcoming, int rewindWindow,
                         const session::MotionUpdate& update) {
        auto& ticks = history.ticks;
        if (upcoming.lastTeleport && update.tick <= *upcoming.lastTeleport) {
            return ticks.size();
        }
        const size_t first = player_movement::MotionReplayIndex(ticks, rewindWindow, update.tick);
        if (first == ticks.size()) {
            upcoming.motion.push_back(update);
        } else {
            ticks[first].motion = update.velocity;
        }
        return first;
    }

    size_t insertTeleport(PredictedTicks& history, UpcomingUpdates& upcoming,
                          const session::ServerMotion& teleport) {
        auto& ticks = history.ticks;
        upcoming.lastTeleport = teleport.tick;
        std::erase_if(upcoming.motion, [&](const auto& motion) {
            return motion.tick <= teleport.tick;
        });
        const auto next = std::ranges::find_if(ticks, [&](const PredictedTick& tick) {
            return tick.tick > teleport.tick;
        });
        if (next == ticks.end()) {
            upcoming.teleports.push_back(teleport);
        } else {
            next->teleport = teleport;
            if (next->tick == teleport.tick + 1) {
                next->motion.reset();
            }
        }
        return static_cast<size_t>(next - ticks.begin());
    }

    float correctFreeze(const PredictedTicks& history, const session::FreezeUpdate& update, float strength) {
        const auto& ticks = history.ticks;
        if (update.tick == 0 || ticks.empty() || update.tick < ticks.front().tick ||
            update.tick > ticks.back().tick) {
            return strength;
        }
        const auto next = std::ranges::find(ticks, update.tick + 1, &PredictedTick::tick);
        const bool newest = update.tick == ticks.back().tick;
        if (next != ticks.end() ? next->freeze == update.strength : newest && strength == update.strength) {
            return strength;
        }
        strength = update.strength;
        for (const PredictedTick& tick : ticks) {
            if (tick.tick > update.tick) {
                strength = physics::bds::FreezeStep(strength, tick.freezeRising);
            }
        }
        return strength;
    }
}
