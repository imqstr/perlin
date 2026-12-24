#include "client/systems/player/system/bedrock/travel/SpinAttackSystem.hpp"

#include "world/movement/SineTable.hpp"

#include <cmath>

namespace perlin::movement {
    namespace bds = physics::bds;

    void findSpinTargets(Query<Read<NearbyMobs>, Maybe<RiptideRequest, SpinAttack>> actors,
                         Change<SpinTargets> targets) {
        targets.clear();
        for (const auto [actor, mobs] : actors.each()) {
            if (actors.hasAny<RiptideRequest, SpinAttack>(actor)) {
                targets.put(actor, {mobs.boxes});
            }
        }
    }

    void startSpinAttack(Query<ReadWrite<physics::State>, Read<RiptideRequest>, Read<Look>, Has<Travelling>,
                               Maybe<HeadInWater>>
                             actors,
                         Change<RiptideRequest> requests, Change<SpinAttack> spins,
                         Change<SpinStarted> started) {
        const auto mul = [](float a, float b) {
            return bds::detail::Round(a * b);
        };
        const auto add = [](float a, float b) {
            return bds::detail::Round(a + b);
        };
        const auto div = [](float a, float b) {
            return bds::detail::Round(a / b);
        };
        const auto sine = [](float coordinate) {
            return bds::CurrentSineEntry(bds::SineIndex(coordinate));
        };
        started.clear();
        for (const auto [actor, state, request, look] : actors.each()) {
            const float yawCoordinate = mul(mul(state.yaw, 0.017453292f), 10430.378f);
            const float pitchCoordinate = mul(mul(0.017453292f, -look.pitch), 10430.378f);
            const float pitchCos = sine(add(pitchCoordinate, 16384.0f));
            const float pitchSin = sine(pitchCoordinate);
            const float lookX = mul(-sine(yawCoordinate), pitchCos);
            const float lookZ = mul(pitchCos, sine(add(16384.0f, yawCoordinate)));
            const float length =
                std::sqrt(add(mul(lookZ, lookZ), add(mul(pitchSin, pitchSin), mul(lookX, lookX))));

            const bool tiny = length < 1.0e-4f;
            const float unitX = tiny ? 0.0f : div(lookX, length);
            const float unitY = tiny ? 0.0f : div(-pitchSin, length);
            const float unitZ = tiny ? 0.0f : div(lookZ, length);
            const float force = mul(mul(add(static_cast<float>(request.level), 1.0f), 0.25f), 3.0f);
            float pushY = mul(unitY, force);
            if (state.onGround) {
                const bool wades = state.inWater && !actors.has<HeadInWater>(actor);
                pushY = wades ? mul(div(pushY, 0.8f), 0.98f) : add(pushY, 0.08f);
            }
            const auto velocity = physics::VelocityOf(state);
            physics::SetVelocity(state, {add(velocity.x, mul(unitX, force)), add(velocity.y, pushY),
                                         add(mul(force, unitZ), velocity.z)});
            state.spinAttack = true;
            spins.put(actor);
            started.put(actor);
        }
        requests.clear();
    }

    void endSpinAttack(
        Query<ReadWrite<physics::State>, ReadWrite<SpinAttack>, Has<Travelling>, Maybe<SpinTargets>> spinners,
        Change<SpinAttack> spins, Change<SpinEnded> ended) {
        const auto grow = [](double edge, float amount) {
            return static_cast<double>(static_cast<float>(edge) + amount);
        };
        ended.clear();
        for (const auto [actor, state, spin] : spinners.each()) {
            const auto body = physics::BoundingBox(state, false);
            const physics::Box reach{grow(body.x0, -1.0f), grow(body.y0, -1.0f), grow(body.z0, -1.0f),
                                     grow(body.x1, 1.0f),  grow(body.y1, 1.0f),  grow(body.z1, 1.0f)};
            bool ends = state.horizontalCollision;
            if (const auto* targets = spinners.find<SpinTargets>(actor)) {
                for (const auto& mob : targets->boxes) {
                    if (reach.Intersects(mob)) {
                        const auto velocity = physics::VelocityOf(state);
                        physics::SetVelocity(state,
                                             {velocity.x * -0.2f, velocity.y * -0.2f, velocity.z * -0.2f});
                        ends = true;
                    }
                }
            }
            const int elapsed = spin.ticks++;
            if (ends || elapsed > 18 || (elapsed >= 5 && state.onGround)) {
                state.spinAttack = false;
                spins.remove(actor);
                ended.put(actor);
            }
        }
    }
}
