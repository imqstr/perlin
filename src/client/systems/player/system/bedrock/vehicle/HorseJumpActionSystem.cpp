#include "client/systems/player/system/bedrock/vehicle/HorseJumpActionSystem.hpp"

#include "world/movement/Jump.hpp"
#include "world/movement/SineTable.hpp"

namespace perlin::movement::vehicle {
    namespace {
        namespace bds = physics::bds;

        bool jumpsFromReducingBlock(const physics::State& state, const physics::World& world) {
            bds::JumpParameters probe;
            probe.bodyMinimumY = static_cast<float>(physics::BoundingBox(state, false).y0);
            probe.position = {static_cast<float>(state.x), static_cast<float>(state.y),
                              static_cast<float>(state.z)};
            return bds::GroundJump(probe,
                                   [&](bds::BlockPosition at) {
                                       return world.Query(at[0], at[1], at[2]).jumpProperties;
                                   })
                .trigger.reducedSurface;
        }
    }

    void jumpHorses(
        Query<ReadWrite<physics::State>, Read<TravelIntent>, Read<PendingJump>, Read<HorseTraits>> horses,
        Shared<Terrain> terrain, Change<PendingJump> jumps) {
        for (const auto [horse, state, intent, pending, traits] : horses.each()) {
            if (!traits.jumpStrength || !state.onGround) {
                continue;
            }
            const float scale = pending.scale;
            state.vy = (*traits.jumpStrength * scale) *
                       (jumpsFromReducingBlock(state, *terrain->blocks) ? 0.6f : 1.0f);
            if (intent.forward > 0.0f) {
                const float angle = (state.yaw * 0.017453292f) * 10430.378f;
                state.vx = static_cast<float>(state.vx) -
                           (bds::CurrentSineEntry(bds::SineIndex(angle)) * 0.4f) * scale;
                state.vz = (0.4f * bds::CurrentSineEntry(bds::SineIndex(angle + 16384.0f))) * scale +
                           static_cast<float>(state.vz);
            }
            jumps.remove(horse);
        }
    }
}
