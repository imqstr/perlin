#include "client/systems/player/system/bedrock/decision/ForcedSneakSystem.hpp"

namespace perlin::movement {
    void forceSneaking(Query<Read<Headroom>, Maybe<SwimBlocked, Upright>> actors,
                       Change<ForcedSneak> forcedSneak) {
        for (const auto [actor, headroom] : actors.each()) {
            forcedSneak.set(actor,
                            headroom == Headroom::Sneaking && actors.hasAny<SwimBlocked, Upright>(actor));
        }
    }
}
