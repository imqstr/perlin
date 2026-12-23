#include "client/systems/player/system/SwimIntentSystem.hpp"

#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Headroom.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/SwimBlocked.hpp"
#include "client/systems/player/component/SwimInput.hpp"
#include "client/systems/player/component/SwimRequest.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "client/systems/player/component/Upright.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement {
    namespace {
        bool gapEndsSwim(Headroom headroom, const SwimInput& input, const physics::State& state) {
            switch (headroom) {
            case Headroom::Sneaking:
                return !input.pushes;
            case Headroom::Crawling:
                return !state.inWater;
            default:
                return false;
            }
        }

        void requestStart(entt::registry& actors) {
            const auto walkers =
                actors.view<const SwimInput, const Headroom, const physics::State>(entt::exclude<Swimming>);
            for (const auto [actor, input, headroom, state] : walkers.each()) {
                const bool dives =
                    input.headInWater && input.canDive && input.sprints && !actors.all_of<Flying>(actor);
                const bool squeezed =
                    headroom == Headroom::Crawling && state.inWater && actors.all_of<Upright>(actor);
                if (!dives && !squeezed) {
                    continue;
                }
                if (gapEndsSwim(headroom, input, state)) {
                    actors.emplace<SwimBlocked>(actor);
                } else {
                    actors.emplace<SwimRequest>(actor, SwimRequest::Start);
                }
            }
        }

        void requestStop(entt::registry& actors) {
            const auto swimmers =
                actors.view<const Swimming, const SwimInput, const Headroom, const physics::State>();
            for (const auto [actor, input, headroom, state] : swimmers.each()) {
                const bool blocked = gapEndsSwim(headroom, input, state);
                const bool stands =
                    headroom == Headroom::Standing &&
                    (!input.moves || input.hungry || !input.touchesWater || actors.all_of<Passenger>(actor));
                if (blocked) {
                    actors.emplace<SwimBlocked>(actor);
                }
                if (blocked || stands) {
                    actors.emplace<SwimRequest>(actor, SwimRequest::Stop);
                }
            }
        }
    }

    void requestSwimming(entt::registry& actors) {
        actors.clear<SwimRequest, SwimBlocked>();
        requestStart(actors);
        requestStop(actors);
    }
}
