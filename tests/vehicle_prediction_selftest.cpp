#include "client/systems/player/component/MovingPlayer.hpp"
#include "client/systems/player/component/SetFlag.hpp"
#include "client/systems/player/vehicle/DrivenVehicle.hpp"
#include "client/systems/player/vehicle/VehiclePose.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <entt/entity/registry.hpp>
#include <vector>

using namespace perlin;
using namespace perlin::movement;
using namespace perlin::movement::vehicle;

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

    template <class Kind, class Tick> struct Ride {
        Floor floor;
        entt::registry vehicles;
        entt::entity vehicle = spawn(vehicles, Kind{});
        TickHistory<Tick>& history = vehicles.get<TickHistory<Tick>>(vehicle);
        std::vector<VehiclePose> poses;

        VehiclePose pose() const {
            return poseOf(vehicles, vehicle);
        }
        void tick() {
            drive(vehicles, floor);
            poses.push_back(pose());
            stamp(vehicles, poses.size());
        }
        bool answer(const session::VehicleCorrection& correction) {
            return correct(vehicles, correction, floor);
        }
        // The server's answer that agrees with a tick.
        session::VehicleCorrection confirm(uint64_t tick) const {
            const auto& pose = poses[tick - 1];
            session::VehicleCorrection out{.tick = tick, .onGround = pose.onGround};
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

    using BoatRide = Ride<DrivenBoat, BoatTick>;
    using HorseRide = Ride<DrivenHorse, HorseTick>;

    template <class Ride> void testCorrections(Ride& ride) {
        for (int i = 0; i < 10; ++i) {
            ride.tick();
        }
        const auto before = ride.pose();
        check(!ride.answer(ride.confirm(3)), "a confirmed tick leaves the vehicle alone");
        check(ride.pose().position == before.position && ride.pose().velocity == before.velocity,
              "a confirmed tick keeps the present");
        check(ride.history.ticks.front().tick == 3, "ticks before the answer are forgotten");
        check(!ride.answer({.tick = 1}), "an answer to a forgotten tick is ignored");
        check(!ride.answer({.tick = 50}) && ride.history.ticks.empty(),
              "an answer to an unknown tick leaves the vehicle alone");

        for (int i = 0; i < 5; ++i) {
            ride.tick();
        }
        auto moved = ride.confirm(12);
        moved.pos[0] += 3;
        const auto expected = ride.pose().position.x + 3;
        check(ride.answer(moved), "a wrong tick moves the vehicle");
        const auto now = ride.pose();
        check(std::abs(now.position.x - expected) < 1e-3, "the later ticks are driven again");
        ride.history.ticks.back().after.restore(ride.vehicles, ride.vehicle);
        check(ride.pose().position == now.position, "the history ends at the vehicle");
        check(before.position != now.position, "the vehicle travels");
    }

    void testLimit() {
        BoatRide ride;
        for (int i = 0; i < 250; ++i) {
            ride.tick();
        }
        check(ride.history.ticks.size() == 200, "the history has a limit");
    }

    void testUnsent() {
        BoatRide ride;
        ride.tick();
        stamp(ride.vehicles, 0);
        ride.tick();
        check(ride.answer({.tick = 2, .pos = {5, 64, 5}}),
              "a tick that was not sent does not hide the later ones");
    }

    void testLeash() {
        BoatRide ride;
        ride.vehicles.get<Position>(ride.vehicle).y = 90;
        ride.vehicles.get<Velocity>(ride.vehicle).x = 0.5f;
        setFlag<Leashed>(ride.vehicles, ride.vehicle, true);
        ride.tick();
        ride.tick();
        setFlag<Leashed>(ride.vehicles, ride.vehicle, false);
        for (int i = 0; i < 6; ++i) {
            ride.tick();
        }
        auto moved = ride.confirm(1);
        moved.pos[0] += 3;
        const double expected = ride.pose().position.x + 3;
        check(ride.answer(moved), "a wrong tick moves the leashed boat");
        check(std::abs(ride.pose().position.x - expected) < 1e-3,
              "a boat freed from its leash is driven again without it");
    }

    void testHorseJump() {
        HorseRide ride;
        auto& body = ride.vehicles.get<physics::State>(ride.vehicle);
        body.y = 64;
        body.onGround = true;
        body.mobSize = std::array<float, 2>{1.4f, 1.6f};
        ride.vehicles.get<HorseTraits>(ride.vehicle).jumpStrength = 0.7f;
        auto& rider = ride.vehicles.get<RiderInput>(ride.vehicle);
        rider.jump = true;
        for (int i = 0; i < 6; ++i) {
            ride.tick();
        }
        check(ride.pose().position.y == 64, "a horse waits while the jump is charged");
        rider.jump = false;
        ride.tick();
        const auto leap = ride.pose();
        check(leap.position.y > 64.3, "a horse jumps when the key is released");

        auto moved = ride.confirm(2);
        moved.pos[0] += 3;
        check(ride.answer(moved), "a wrong tick moves the horse");
        check(ride.pose().position.y == leap.position.y, "the charged jump is driven again");
    }
}

int main() {
    BoatRide boat;
    boat.vehicles.get<Position>(boat.vehicle).y = 64;
    boat.vehicles.get<RiderInput>(boat.vehicle) = {.forward = 1, .strafe = -0.2f};
    testCorrections(boat);

    HorseRide horse;
    auto& body = horse.vehicles.get<physics::State>(horse.vehicle);
    body.y = 64;
    body.onGround = true;
    body.mobSize = std::array<float, 2>{1.4f, 1.6f};
    horse.vehicles.get<RiderInput>(horse.vehicle).forward = 1;
    horse.vehicles.get<HorseTraits>(horse.vehicle).speed = 0.2f;
    testCorrections(horse);

    testLimit();
    testUnsent();
    testLeash();
    testHorseJump();

    std::puts(failures ? "vehicle prediction selftest FAILED" : "vehicle prediction selftest ok");
    return failures ? 1 : 0;
}
