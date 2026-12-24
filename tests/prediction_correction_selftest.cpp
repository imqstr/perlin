#include "client/systems/player/component/bedrock/UpcomingUpdates.hpp"
#include "client/systems/player/correction/MovementFlagCorrection.hpp"
#include "client/systems/player/correction/PositionCorrection.hpp"
#include "client/systems/player/correction/Replay.hpp"

#include <cmath>
#include <cstdio>

using namespace perlin;
using namespace perlin::movement;

namespace {
    int failures = 0;

    void check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }

    struct Air final : physics::World {
        physics::BlockShape Query(int, int, int) const override {
            return {};
        }
    };

    // A player who falls through the ticks 1 to 10.
    struct Fall {
        Air air;
        PredictedTicks history;
        UpcomingUpdates upcoming;
        physics::State state;

        Fall() {
            state.y = 100;
            for (uint64_t tick = 1; tick <= 10; ++tick) {
                PredictedTick next{.tick = tick, .simulated = true};
                next.before = state;
                physics::Step(state, next.input, next.attributes, air);
                next.after = state;
                history.record(std::move(next));
            }
        }
        size_t end() const {
            return history.ticks.size();
        }
        physics::State replayFrom(size_t first) {
            return replay(history, first, history.ticks[first].before, air);
        }
    };

    session::ServerMotion teleport(uint64_t tick, double x) {
        session::ServerMotion out{.poseChanged = true, .teleport = true, .filterTravel = true, .tick = tick};
        out.pos[0] = x;
        out.pos[1] = 100;
        return out;
    }

    void testReplay() {
        Fall fall;
        const auto landed = fall.replayFrom(3);
        check(landed.y == fall.state.y && landed.vy == fall.state.vy,
              "replaying unchanged ticks ends at the same place");
    }

    void testMotion() {
        Fall fall;
        const auto first = correctMotion(fall.history, fall.upcoming, 40, {5, {1, 0, 0}});
        check(first == 5 && fall.replayFrom(first).x > 1, "a velocity pushes from the tick after its stamp");
        check(correctMotion(fall.history, fall.upcoming, 40, {10, {1, 0, 0}}) == fall.end(),
              "a velocity for the newest tick waits");
        check(fall.upcoming.takeMotion().has_value() && !fall.upcoming.takeMotion(),
              "the next tick takes the waiting velocity once");
    }

    void testTeleport() {
        Fall fall;
        fall.upcoming.motion.push_back({4, {1, 0, 0}});
        const auto first = insertTeleport(fall.history, fall.upcoming, teleport(5, 8));
        check(first == 5 && fall.replayFrom(first).x == 8, "the ticks after a teleport start from its place");
        check(fall.upcoming.motion.empty(), "a teleport drops the velocity from before it");
        check(correctMotion(fall.history, fall.upcoming, 40, {5, {1, 0, 0}}) == fall.end() &&
                  fall.upcoming.motion.empty(),
              "a velocity from before the teleport is ignored");

        insertTeleport(fall.history, fall.upcoming, teleport(10, 20));
        check(!fall.upcoming.takeTeleport(10), "a teleport waits for the tick after its stamp");
        const auto due = fall.upcoming.takeTeleport(11);
        check(due && due->pos[0] == 20, "the tick after the stamp takes the teleport");
        check(!fall.upcoming.takeTeleport(12), "a teleport is taken once");
    }

    void testPosition() {
        Fall fall;
        session::ServerMotion server{.correction = true, .tick = 4};
        auto* predicted = fall.history.rewind(4);
        check(predicted && fall.end() == 7, "a correction forgets the ticks before it");
        place(predicted->after, server);
        check(agrees(predicted->after, server), "a corrected tick agrees with the server");
        server.pos[2] += 0.01;
        check(!agrees(predicted->after, server), "a centimetre is a disagreement");
        server.pos[2] -= 0.01;
        server.onGround = true;
        check(!agrees(predicted->after, server), "standing on the ground must agree as well");
        check(!fall.history.rewind(2), "a correction for a forgotten tick finds nothing");
    }

    void testFlags() {
        Fall fall;
        const auto start = correctMovementFlags(
            fall.history, 40, {.tick = 6, .gliding = true, .sprinting = false}, {}, fall.state);
        check(start.gliding == true && !start.sprinting && start.firstReplayed == 6,
              "a glide that the server started covers the ticks since");
        check(!fall.history.ticks[5].input.gliding && fall.history.ticks[6].input.gliding,
              "the stamped tick stays as it was");

        const auto stop = correctMovementFlags(fall.history, 40, {.tick = 6}, {.gliding = true}, fall.state);
        check(!stop.gliding && stop.firstReplayed == fall.end(),
              "flags that agree with their tick change nothing");

        const auto now =
            correctMovementFlags(fall.history, 0, {.sprinting = true}, {.gliding = true}, fall.state);
        check(now.sprinting == true && now.gliding == false && now.firstReplayed == fall.end(),
              "without a rewind window the flags apply now");
    }

    void testGlideOverSwim() {
        Fall fall;
        fall.history.ticks[6].input.swimming = true;
        correctMovementFlags(fall.history, 40, {.tick = 6, .gliding = true, .sprinting = false}, {},
                             fall.state);
        check(fall.history.ticks[6].input.gliding && !fall.history.ticks[6].input.swimming,
              "a tick that the server turns into a glide does not swim");
        fall.history.ticks[7].input.glideLift = true;
        correctMovementFlags(fall.history, 40, {.tick = 7}, {.gliding = true}, fall.state);
        const auto& stopped = fall.history.ticks[7].input;
        check(!stopped.gliding && !stopped.glideLift, "a tick without a glide is not lifted by it");
    }

    void testFreeze() {
        Fall fall;
        check(correctFreeze(fall.history, {.tick = 10, .strength = 0.5f}, 0.5f) == 0.5f,
              "a confirmed freeze stays");
        check(correctFreeze(fall.history, {.tick = 40, .strength = 0.5f}, 0.1f) == 0.1f,
              "a freeze for an unknown tick is ignored");
        check(correctFreeze(fall.history, {.tick = 8, .strength = 0.5f}, 0.1f) < 0.5f,
              "a wrong freeze thaws through the ticks since");
    }
}

int main() {
    testReplay();
    testMotion();
    testTeleport();
    testPosition();
    testFlags();
    testGlideOverSwim();
    testFreeze();

    std::puts(failures ? "prediction correction selftest FAILED" : "prediction correction selftest ok");
    return failures ? 1 : 0;
}
