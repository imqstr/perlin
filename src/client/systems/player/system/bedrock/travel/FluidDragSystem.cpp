#include "client/systems/player/system/bedrock/travel/FluidDragSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"
#include "world/movement/WaterDrag.hpp"

namespace perlin::movement {
    void dragInWater(Query<ReadWrite<physics::State>, Read<physics::Attributes>, Has<WaterTravel>,
                           Maybe<Gliding, Sprinting, Swimming, physics::bds::MovementEffects>>
                         actors) {
        for (const auto [actor, state, attributes] : actors.each()) {
            physics::SetVelocity(state, physics::bds::WaterDrag(physics::VelocityOf(state), state.onGround,
                                                                actors.has<Sprinting>(actor),
                                                                swimBoost(actors, actor),
                                                                attributes.waterWalkSpeedEnchant));
        }
    }

    void dragInLava(Query<ReadWrite<physics::State>, Has<LavaTravel>> actors) {
        for (const auto [actor, state] : actors.each()) {
            const auto velocity = physics::VelocityOf(state);
            physics::SetVelocity(state, {velocity.x * 0.5f, velocity.y * 0.5f, velocity.z * 0.5f});
        }
    }
}
