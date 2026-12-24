#include "client/systems/player/system/bedrock/decision/LookHeightSystem.hpp"
#include "world/movement/Rotation.hpp"
#include "world/movement/SineTable.hpp"

namespace perlin::movement {
    void measureLookHeight(Query<Read<LastRotation>, Read<Look>, ReadWrite<LookHeight>> actors) {
        namespace bds = physics::bds;
        for (const auto [actor, last, look, height] : actors.each()) {
            const float pitch = bds::InterpolateAngle(last.rotation.pitch, -look.pitch, 1.0f);
            const float angle = bds::detail::Round(bds::detail::Round(pitch * -0.017453292f) * 10430.378f);
            height.y = bds::CurrentSineEntry(bds::SineIndex(angle));
            height.ahead = bds::CurrentSineEntry(bds::SineIndex(bds::detail::Round(angle + 16384.0f)));
        }
    }
}
