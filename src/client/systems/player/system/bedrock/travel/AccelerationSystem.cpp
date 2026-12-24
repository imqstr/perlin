#include "client/systems/player/system/bedrock/travel/AccelerationSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"
#include "world/movement/RelativeMovement.hpp"
#include "world/movement/WaterDrag.hpp"

#include <bit>

namespace perlin::movement {
    namespace bds = physics::bds;

    namespace {
        void accelerate(physics::State& state, const TravelIntent& intent, float speed,
                        const physics::Attributes& attributes) {
            const auto move =
                attributes.currentMovementMath ? bds::CurrentRelativeMovement : bds::RelativeMovement;
            physics::SetVelocity(state, move(physics::VelocityOf(state), state.yaw,
                                             {-intent.strafe, 0.0f, intent.forward}, speed));
        }

        float walkingSpeed(const physics::State& state, const physics::Attributes& attributes,
                           const Footing& footing, bool sprints) {
            if (state.onGround) {
                const bool slows = footing.soulSand && !attributes.soulSpeed;
                return bds::GroundAcceleration(attributes.speed,
                                               slows ? footing.friction * 1.225f : footing.friction);
            }
            return attributes.airSpeed.value_or(sprints ? std::bit_cast<float>(0x3cd4fdf3u) : 0.02f);
        }
    }

    void accelerateInWater(Query<ReadWrite<physics::State>, Read<TravelIntent>, Read<physics::Attributes>,
                                 Has<WaterTravel>, Maybe<Gliding, Swimming, physics::bds::MovementEffects>>
                               actors) {
        for (const auto [actor, state, intent, attributes] : actors.each()) {
            const float speed = bds::WaterAcceleration(
                attributes.speed, attributes.underwaterSpeed, attributes.speed, swimBoost(actors, actor),
                attributes.waterWalkSpeedEnchant, false, state.onGround, true);
            accelerate(state, intent, speed, attributes);
        }
    }

    void accelerateInLava(
        Query<ReadWrite<physics::State>, Read<TravelIntent>, Read<physics::Attributes>, Has<LavaTravel>>
            actors) {
        for (const auto [actor, state, intent, attributes] : actors.each()) {
            accelerate(state, intent, attributes.lavaSpeed, attributes);
        }
    }

    void accelerateWalking(Query<ReadWrite<physics::State>, Read<TravelIntent>, Read<physics::Attributes>,
                                 Read<Footing>, Has<WalkTravel>, Maybe<Sprinting>>
                               actors) {
        for (const auto [actor, state, intent, attributes, footing] : actors.each()) {
            accelerate(state, intent, walkingSpeed(state, attributes, footing, actors.has<Sprinting>(actor)),
                       attributes);
        }
    }

    void accelerateFlight(Query<ReadWrite<physics::State>, Read<TravelIntent>, Read<physics::Attributes>,
                                Read<FlySpeed>, Has<FlightTravel>, Maybe<Sprinting>>
                              flyers) {
        for (const auto [actor, state, intent, attributes, speed] : flyers.each()) {
            accelerate(state, intent, speed.horizontal * (flyers.has<Sprinting>(actor) ? 2.0f : 1.0f),
                       attributes);
        }
    }
}
