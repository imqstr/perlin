#include "client/systems/player/system/bedrock/LookHeightSystem.hpp"
#include "world/movement/Rotation.hpp"
#include "world/movement/SineTable.hpp"

namespace perlin::movement {
    void measureLookHeight(Query<Read<physics::State>, Read<Look>, ReadWrite<LookHeight>> actors) {
        namespace bds = physics::bds;
        for (const auto [actor, state, look, height] : actors.each()) {
            const float pitch = bds::InterpolateAngle(state.previousRotation.pitch, -look.pitch, 1.0f);
            const float angle = bds::detail::Round(bds::detail::Round(pitch * -0.017453292f) * 10430.378f);
            height.y = bds::CurrentSineEntry(bds::SineIndex(angle));
        }
    }
}
