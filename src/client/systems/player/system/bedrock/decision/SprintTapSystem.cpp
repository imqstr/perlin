#include "client/systems/player/system/bedrock/decision/SprintTapSystem.hpp"

namespace perlin::movement {
    void ageSprintTaps(Query<ReadWrite<SprintTap>, Maybe<ItemUseSlowdown>> tapping, Change<SprintTap> taps) {
        for (const auto [actor, tap] : tapping.each()) {
            if (tapping.has<ItemUseSlowdown>(actor) || --tap.ticks == 0) {
                taps.remove(actor);
            }
        }
    }
}
