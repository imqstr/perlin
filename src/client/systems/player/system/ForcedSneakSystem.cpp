#include "client/systems/player/system/ForcedSneakSystem.hpp"

#include "client/systems/player/component/ForcedSneak.hpp"
#include "client/systems/player/component/Headroom.hpp"
#include "client/systems/player/component/SetFlag.hpp"
#include "client/systems/player/component/SwimBlocked.hpp"
#include "client/systems/player/component/Upright.hpp"

namespace perlin::movement {
    void forceSneaking(entt::registry& actors) {
        for (const auto [actor, headroom] : actors.view<const Headroom>().each()) {
            setFlag<ForcedSneak>(
                actors, actor, headroom == Headroom::Sneaking && actors.any_of<SwimBlocked, Upright>(actor));
        }
    }
}
