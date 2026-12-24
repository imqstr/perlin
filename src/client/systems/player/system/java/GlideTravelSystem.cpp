#include "client/systems/player/system/java/GlideTravelSystem.hpp"

#include "world/movement/java/1.8.9/Physics.hpp"

#include <algorithm>
#include <cmath>
#include <glm/vec3.hpp>
#include <numbers>

namespace perlin::movement {
    namespace {
        using physics::java189::JavaCos;
        using physics::java189::JavaSin;

        glm::dvec3 viewOf(float yawDegrees, float pitchDegrees) {
            const float pitch = pitchDegrees * 0.017453292f;
            const float yaw = -yawDegrees * 0.017453292f - std::numbers::pi_v<float>;
            const float level = -JavaCos(-pitch);
            return {JavaSin(yaw) * level, JavaSin(-pitch), JavaCos(yaw) * level};
        }
    }

    void steerJava1122Glide(JavaWalkers<ReadWrite<physics::State>, Read<Gliding>, Read<LookPitch>,
                                        Without<TravelsInLava, TravelsInWater>>
                                gliders) {
        for (const auto [actor, state, glide, look] : gliders.each()) {
            if (state.vy > -.5) {
                state.fallDistance = 1.f;
            }
            const float pitch = look.degrees * 0.017453292f;
            const glm::dvec3 view = viewOf(state.yaw, look.degrees);
            const double horizontal = std::sqrt(view.x * view.x + view.z * view.z);
            const double speed = std::sqrt(state.vx * state.vx + state.vz * state.vz);
            const double length = std::sqrt(view.x * view.x + view.y * view.y + view.z * view.z);
            const float cosine = JavaCos(pitch);
            const float lift = static_cast<float>(double(cosine) * cosine * std::min(1.0, length / .4));
            state.vy += -.08 + double(lift) * .06;
            if (state.vy < 0 && horizontal > 0) {
                const double dive = state.vy * -.1 * lift;
                state.vy += dive;
                state.vx += view.x * dive / horizontal;
                state.vz += view.z * dive / horizontal;
            }
            if (pitch < 0 && horizontal > 0) {
                const double climb = speed * -JavaSin(pitch) * .04;
                state.vy += climb * 3.2;
                state.vx -= view.x * climb / horizontal;
                state.vz -= view.z * climb / horizontal;
            }
            if (horizontal > 0) {
                state.vx += (view.x / horizontal * speed - state.vx) * .1;
                state.vz += (view.z / horizontal * speed - state.vz) * .1;
            }
            state.vx *= double(.99f);
            state.vy *= double(.98f);
            state.vz *= double(.99f);
        }
    }

    void stopJava1201Glide(
        JavaWalkers<Read<physics::State>, Read<Gliding>, Maybe<TravelsInLava, TravelsInWater>> gliders,
        Change<Gliding> gliding) {
        for (const auto [actor, state, glide] : gliders.each()) {
            if (state.onGround || gliders.hasAny<TravelsInLava, TravelsInWater>(actor)) {
                gliding.remove(actor);
            }
        }
    }

    void steerJava1201Glide(
        JavaWalkers<ReadWrite<physics::State>, Read<Gliding>, Read<LookPitch>, Read<Weight>> gliders) {
        for (const auto [actor, state, glide, look, weight] : gliders.each()) {
            const float yaw = state.yaw * 0.017453292f;
            const float angle = look.degrees * 0.017453292f;
            const float horizontal = JavaCos(angle);
            const double lookX = -JavaSin(yaw) * horizontal;
            const double lookZ = JavaCos(yaw) * horizontal;
            const double length = std::sqrt(lookX * lookX + lookZ * lookZ);
            const double speed = std::sqrt(state.vx * state.vx + state.vz * state.vz);
            const double cosine = std::cos(double(angle));
            const double lift = cosine * cosine;

            state.vy += weight.value * (-1.0 + lift * 0.75);
            if (length > 0) {
                if (state.vy < 0) {
                    const double dive = state.vy * -0.1 * lift;
                    state.vx += lookX * dive / length;
                    state.vy += dive;
                    state.vz += lookZ * dive / length;
                }
                if (angle < 0) {
                    const double climb = speed * -JavaSin(angle) * 0.04;
                    state.vx -= lookX * climb / length;
                    state.vy += climb * 3.2;
                    state.vz -= lookZ * climb / length;
                }
                state.vx += (lookX / length * speed - state.vx) * 0.1;
                state.vz += (lookZ / length * speed - state.vz) * 0.1;
            }
            state.vx *= 0.99f;
            state.vy *= 0.98f;
            state.vz *= 0.99f;
        }
    }

    void landJava1201Glide(JavaWalkers<Read<physics::State>, Read<Gliding>> gliders,
                           Change<Gliding> gliding) {
        for (const auto [actor, state, glide] : gliders.each()) {
            if (state.onGround) {
                gliding.remove(actor);
            }
        }
    }

    void boostJavaGliders(
        JavaWalkers<ReadWrite<physics::State>, Read<Gliding>, Read<LookPitch>, Read<AttachedRockets>>
            gliders) {
        for (const auto [actor, state, glide, look, rockets] : gliders.each()) {
            const glm::dvec3 view = viewOf(state.yaw, look.degrees);
            for (size_t i = 0; i < rockets.count; ++i) {
                state.vx += view.x * .1 + (view.x * 1.5 - state.vx) * .5;
                state.vy += view.y * .1 + (view.y * 1.5 - state.vy) * .5;
                state.vz += view.z * .1 + (view.z * 1.5 - state.vz) * .5;
            }
        }
    }
}
