#include "client/systems/player/system/SwimActionSystem.hpp"

#include "client/systems/player/component/SetFlag.hpp"
#include "client/systems/player/component/SwimRequest.hpp"
#include "client/systems/player/component/Swimming.hpp"

namespace perlin::movement {
    void applySwimRequests(entt::registry& actors) {
        for (const auto [actor, request] : actors.view<const SwimRequest>().each()) {
            setFlag<Swimming>(actors, actor, request == SwimRequest::Start);
        }
    }
}
