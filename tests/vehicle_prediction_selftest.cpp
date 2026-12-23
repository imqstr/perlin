#include "client/systems/player/VehiclePose.hpp"
#include "client/systems/player/component/RidingBoat.hpp"
#include "client/systems/player/component/RidingHorse.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/component/VehicleMoved.hpp"
#include "client/systems/player/system/VehicleTick.hpp"

#include <cmath>
#include <cstdio>
#include <entt/entity/registry.hpp>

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

    struct Floor final : physics::World {
        physics::BlockShape Query(int, int y, int) const override {
            physics::BlockShape shape;
            if (y < 64) {
                shape.boxes.push_back({0, 0, 0, 1, 1, 1});
                shape.isAir = false;
            }
            return shape;
        }
    };

    template <class Riding> struct Ride {
        Floor floor;
        entt::registry actors;
        entt::entity player = actors.create();
        Riding& riding = actors.template emplace<Riding>(player);
        uint64_t sent = 0;

        Ride() {
            actors.ctx().insert_or_assign(Terrain{&floor});
        }
        void tick() {
            ecs::run(vehicleTick, actors);
            riding.history.ticks.back().tick = ++sent;
            actors.template remove<VehicleMoved>(player);
        }
        bool correct(const session::VehicleCorrection& correction) {
            actors.ctx().insert_or_assign(correction);
            ecs::run(vehicleCorrection, actors);
            return actors.template remove<VehicleMoved>(player) != 0;
        }
        session::VehicleCorrection confirm(size_t index) const {
            const auto& tick = riding.history.ticks[index];
            const auto pose = poseOf(tick.after);
            session::VehicleCorrection out{.tick = tick.tick, .onGround = pose.onGround};
            for (int axis = 0; axis < 3; ++axis) {
                out.pos[axis] = static_cast<float>(pose.position[axis]);
                out.delta[axis] = static_cast<float>(pose.velocity[axis]);
            }
            out.rotation[0] = pose.pitch;
            out.rotation[1] = pose.yaw;
            out.angularVelocity = pose.angularVelocity;
            return out;
        }
    };

    template <class Riding> void testCorrections(Ride<Riding>& ride) {
        for (int i = 0; i < 10; ++i) {
            ride.tick();
        }
        const auto before = poseOf(ride.riding.vehicle);
        check(!ride.correct(ride.confirm(2)), "a confirmed tick leaves the vehicle alone");
        check(ride.riding.history.ticks.front().tick == 3, "ticks before the answer are forgotten");
        check(!ride.correct({.tick = 1}), "an answer to a forgotten tick is ignored");
        check(!ride.correct({.tick = 50}) && ride.riding.history.ticks.empty(),
              "an answer to an unknown tick leaves the vehicle alone");

        for (int i = 0; i < 5; ++i) {
            ride.tick();
        }
        auto moved = ride.confirm(1);
        moved.pos[0] += 3;
        const auto expected = poseOf(ride.riding.vehicle).position.x + 3;
        check(ride.correct(moved), "a wrong tick moves the vehicle");
        const auto now = poseOf(ride.riding.vehicle);
        check(std::abs(now.position.x - expected) < 1e-3, "the later ticks are driven again");
        check(poseOf(ride.riding.history.ticks.back().after).position == now.position,
              "the history ends at the vehicle");
        check(before.position != now.position, "the vehicle travels");
    }

    void testLimit() {
        Ride<RidingBoat> ride;
        for (int i = 0; i < 250; ++i) {
            ride.tick();
        }
        check(ride.riding.history.ticks.size() == 200, "the history has a limit");
    }

    void testUnsent() {
        Ride<RidingBoat> ride;
        ride.tick();
        ride.riding.history.ticks.back().tick = 0;
        ride.tick();
        check(ride.correct({.tick = 2, .pos = {5, 64, 5}}),
              "a tick that was not sent does not hide the later ones");
    }

    void testLeash() {
        Ride<RidingBoat> ride;
        ride.riding.vehicle.y = 90;
        ride.riding.vehicle.vx = 0.5f;
        ride.riding.steering.leashed = true;
        ride.tick();
        ride.tick();
        ride.riding.steering.leashed = false;
        for (int i = 0; i < 6; ++i) {
            ride.tick();
        }
        auto moved = ride.confirm(0);
        moved.pos[0] += 3;
        const double expected = poseOf(ride.riding.vehicle).position.x + 3;
        check(ride.correct(moved), "a wrong tick moves the leashed boat");
        check(std::abs(poseOf(ride.riding.vehicle).position.x - expected) < 1e-3,
              "a boat freed from its leash is driven again without it");
    }
}

int main() {
    Ride<RidingBoat> boat;
    boat.riding.vehicle.y = 64;
    boat.riding.steering = {.moveX = 0.2f, .moveZ = 1, .controlled = true};
    testCorrections(boat);

    Ride<RidingHorse> horse;
    horse.riding.vehicle.state.y = 64;
    horse.riding.vehicle.state.onGround = true;
    horse.riding.vehicle.state.mobSize = std::array<float, 2>{1.4f, 1.6f};
    horse.riding.steering = {.forward = 1, .movement = 0.2f};
    testCorrections(horse);

    testLimit();
    testUnsent();
    testLeash();

    std::puts(failures ? "vehicle prediction selftest FAILED" : "vehicle prediction selftest ok");
    return failures ? 1 : 0;
}
