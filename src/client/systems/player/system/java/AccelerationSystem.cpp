#include "client/systems/player/system/java/AccelerationSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::movement {
    namespace {
        constexpr float kFluidSpeed = 0.02f;

        void accelerate189(physics::State& state, const physics::MoveVector& move, const Heading& heading,
                           float speed) {
            float forward = move.forward, right = move.strafe;
            float length = forward * forward + right * right;
            if (length < 1e-4f) {
                return;
            }
            length = std::max(1.0f, std::sqrt(length));
            forward *= speed / length;
            right *= speed / length;
            state.vx += -right * heading.cosine - forward * heading.sine;
            state.vz += forward * heading.cosine - right * heading.sine;
        }

        void accelerate1201(physics::State& state, const physics::MoveVector& move, const Heading& heading,
                            float speed) {
            double x = -move.strafe, z = move.forward;
            const double lengthSquared = x * x + z * z;
            if (lengthSquared < 1e-7) {
                return;
            }
            if (lengthSquared > 1) {
                const double length = std::sqrt(lengthSquared);
                x /= length;
                z /= length;
            }
            x *= speed;
            z *= speed;
            const double sine = heading.sine, cosine = heading.cosine;
            state.vx += x * cosine - z * sine;
            state.vz += z * cosine + x * sine;
        }

        float floorDrag189(const physics::State& state, const JavaTerrain& terrain) {
            using physics::java189::Floor;
            if (!state.onGround) {
                return 0.91f;
            }
            return terrain.cells.Query(Floor(state.x), Floor(state.y) - 1, Floor(state.z)).friction * 0.91f;
        }

        float floorSpeed189(float speed, float drag) {
            return speed * (0.16277136f / (drag * drag * drag));
        }
    }

    void climbInJava189Flight(
        JavaWalkers<ReadWrite<physics::State>, Read<FlySpeed>, Read<JumpInput>, Read<SneakInput>, Has<Flying>>
            flyers) {
        for (const auto [actor, state, speed, jump, sneak] : flyers.each()) {
            if (sneak.held) {
                state.vy -= 3.0f * speed.value;
            }
            if (jump.held) {
                state.vy += 3.0f * speed.value;
            }
        }
    }

    void
    accelerateJava189Flight(JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>,
                                        Read<FlySpeed>, Read<java::MovementAttribute>, ReadWrite<TravelDrag>,
                                        ReadWrite<FlightClimb>, Has<Flying>, Maybe<Sprinting>>
                                flyers,
                            Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, move, heading, flySpeed, speed, drag, climb] : flyers.each()) {
            climb.speed = state.vy;
            drag.horizontal = floorDrag189(state, *terrain);
            const float airborne = flySpeed.value * (flyers.has<Sprinting>(actor) ? 2.0f : 1.0f);
            accelerate189(state, move, heading,
                          state.onGround ? floorSpeed189(speed.Speed(), drag.horizontal) : airborne);
        }
    }

    void accelerateJava189Swim(
        JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>, Read<ArmorPerks>,
                    Read<java::MovementAttribute>, ReadWrite<TravelDrag>, Has<TravelsInWater>>
            swimmers) {
        for (const auto [actor, state, move, heading, armor, speed, drag] : swimmers.each()) {
            float strider = static_cast<float>(std::clamp(armor.depthStrider, 0, 3));
            if (!state.onGround) {
                strider *= 0.5f;
            }
            drag.horizontal = 0.8f;
            drag.horizontal += (0.54600006f - drag.horizontal) * strider / 3.0f;
            accelerate189(state, move, heading, kFluidSpeed + (speed.Speed() - kFluidSpeed) * strider / 3.0f);
        }
    }

    void accelerateJava189InLava(
        JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>, Has<TravelsInLava>>
            swimmers) {
        for (const auto [actor, state, move, heading] : swimmers.each()) {
            accelerate189(state, move, heading, kFluidSpeed);
        }
    }

    void
    accelerateJava189Walk(JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>,
                                      Read<AirSpeed>, Read<java::MovementAttribute>, ReadWrite<TravelDrag>,
                                      Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
                              walkers,
                          Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, move, heading, airSpeed, speed, drag] : walkers.each()) {
            drag.horizontal = floorDrag189(state, *terrain);
            accelerate189(state, move, heading,
                          state.onGround ? floorSpeed189(speed.Speed(), drag.horizontal) : airSpeed.value);
        }
    }

    void updateJava189AirSpeed(JavaWalkers<ReadWrite<AirSpeed>, Maybe<Sprinting>> walkers) {
        for (const auto [actor, speed] : walkers.each()) {
            speed.value =
                static_cast<float>(double(.02f) + (walkers.has<Sprinting>(actor) ? double(.02f) * .3 : 0.0));
        }
    }

    void accelerateJava1201Flight(
        JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>, Read<FlySpeed>,
                    Read<JumpInput>, Read<SneakInput>, ReadWrite<TravelDrag>, ReadWrite<FlightClimb>,
                    Has<Flying>, Maybe<Sprinting>>
            flyers) {
        for (const auto [actor, state, move, heading, speed, jump, sneak, drag, climb] : flyers.each()) {
            state.vy += float(int(jump.held) - int(sneak.held)) * speed.value * 3.f;
            climb.speed = state.vy;
            drag.horizontal = 0.91f;
            accelerate1201(state, move, heading, speed.value * (flyers.has<Sprinting>(actor) ? 2.f : 1.f));
        }
    }

    void steerJava1201Swim(JavaWalkers<ReadWrite<physics::State>, Read<LookPitch>, Read<JumpInput>,
                                       Has<Swimming, TravelsInWater>>
                               swimmers,
                           Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, pitch, jump] : swimmers.each()) {
            const double lookY = -physics::java189::JavaSin(pitch.degrees * 0.017453292f);
            const double response = lookY < -0.2 ? 0.085 : 0.06;
            if (lookY <= 0 || jump.held || terrain->blockAt(state.x, state.y + 0.9, state.z).fluid == 1) {
                state.vy += (lookY - state.vy) * response;
            }
        }
    }

    void
    accelerateJava1201Swim(JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>,
                                       Read<ArmorPerks>, Read<java::MovementAttribute>, ReadWrite<TravelDrag>,
                                       Has<TravelsInWater>, Maybe<DolphinsGrace, Sprinting>>
                               swimmers) {
        for (const auto [actor, state, move, heading, armor, speed, drag] : swimmers.each()) {
            const float strider = std::clamp(armor.depthStrider, 0, 3) * (state.onGround ? 1.f : 0.5f);
            drag.horizontal = swimmers.has<Sprinting>(actor) ? 0.9f : 0.8f;
            drag.horizontal += (0.54600006f - drag.horizontal) * strider / 3.f;
            if (swimmers.has<DolphinsGrace>(actor)) {
                drag.horizontal = 0.96f;
            }
            accelerate1201(state, move, heading, kFluidSpeed + (speed.Speed() - kFluidSpeed) * strider / 3.f);
        }
    }

    void accelerateJava1201InLava(
        JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>, Has<TravelsInLava>>
            swimmers) {
        for (const auto [actor, state, move, heading] : swimmers.each()) {
            accelerate1201(state, move, heading, kFluidSpeed);
        }
    }

    void accelerateJava1201Walk(
        JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>,
                    Read<java::MovementAttribute>, ReadWrite<TravelDrag>,
                    Without<Flying, Gliding, TravelsInLava, TravelsInWater>, Maybe<Sprinting>>
            walkers,
        Shared<JavaTerrain> terrain) {
        for (const auto [actor, state, move, heading, speed, drag] : walkers.each()) {
            const float friction = physics::java1201::Support(state, terrain->cells).friction;
            drag.horizontal = state.onGround ? friction * 0.91f : 0.91f;
            float acceleration = walkers.has<Sprinting>(actor) ? 0.025999999f : 0.02f;
            if (state.onGround) {
                acceleration = speed.Speed() * (0.21600002f / (friction * friction * friction));
            }
            accelerate1201(state, move, heading, acceleration);
        }
    }
}
