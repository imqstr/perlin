#include "client/systems/player/system/GlideActionSystem.hpp"

#include "client/systems/player/component/GlideRequest.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/SetFlag.hpp"

namespace perlin::movement {
    void applyGlideRequests(entt::registry& actors) {
        for (const auto [actor, request] : actors.view<const GlideRequest>().each()) {
            setFlag<Gliding>(actors, actor, request == GlideRequest::Start);
        }
    }
}
