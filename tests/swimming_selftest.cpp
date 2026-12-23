#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/ForcedSneak.hpp"
#include "client/systems/player/component/Headroom.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/SwimBlocked.hpp"
#include "client/systems/player/component/SwimInput.hpp"
#include "client/systems/player/component/SwimRequest.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "client/systems/player/system/MovementStateTick.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <cstdio>
#include <entt/entity/registry.hpp>

using namespace perlin;
using namespace perlin::movement;

namespace {
    int failures = 0;

    void check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }

    // A player under water who sprints forward.
    struct Diver {
        entt::registry actors;
        entt::entity player = actors.create();
        physics::State& state = actors.emplace<physics::State>(player);
        Headroom& headroom = actors.emplace<Headroom>(player, Headroom::Standing);
        SwimInput& input = actors.emplace<SwimInput>(player, SwimInput{.headInWater = true,
                                                                       .touchesWater = true,
                                                                       .canDive = true,
                                                                       .sprints = true,
                                                                       .pushes = true,
                                                                       .moves = true});

        Diver() {
            state.inWater = true;
        }

        void tick() {
            ecs::run(bedrockMovement.tick, actors);
        }
        bool swimming() const {
            return actors.all_of<Swimming>(player);
        }
        bool blocked() const {
            return actors.all_of<SwimBlocked>(player);
        }
        bool requested(SwimRequest wanted) const {
            const auto* request = actors.try_get<SwimRequest>(player);
            return request && *request == wanted;
        }
    };

    void checkNeeds(bool SwimInput::* need, const char* what) {
        Diver diver;
        diver.input.*need = false;
        diver.tick();
        check(!diver.swimming(), what);
    }

    void checkEnds(bool SwimInput::* input, bool value, const char* what) {
        Diver diver;
        diver.tick();
        diver.input.*input = value;
        diver.tick();
        check(!diver.swimming() && diver.requested(SwimRequest::Stop), what);
    }
}

int main() {
    {
        Diver diver;
        diver.tick();
        check(diver.swimming(), "sprinting under water starts to swim");
        check(diver.requested(SwimRequest::Start), "the start is reported to the server");
        diver.tick();
        check(diver.swimming() && !diver.actors.all_of<SwimRequest>(diver.player),
              "the start is reported once");
        diver.input.sprints = diver.input.canDive = diver.input.headInWater = false;
        diver.tick();
        check(diver.swimming(), "a swimmer who surfaces keeps swimming while they move");
    }
    checkNeeds(&SwimInput::headInWater, "wading does not start to swim");
    checkNeeds(&SwimInput::sprints, "sinking does not start to swim");
    checkNeeds(&SwimInput::canDive, "looking up at the surface does not start to swim");
    checkEnds(&SwimInput::moves, false, "a swimmer who stops moving stands up");
    checkEnds(&SwimInput::touchesWater, false, "leaving the water ends the swim");
    checkEnds(&SwimInput::hungry, true, "a hungry swimmer stands up");
    {
        Diver diver;
        diver.actors.emplace<Flying>(diver.player);
        diver.tick();
        check(!diver.swimming(), "a flying player does not start to swim");
    }
    {
        Diver diver;
        diver.tick();
        diver.actors.emplace<Passenger>(diver.player);
        diver.tick();
        check(!diver.swimming(), "mounting ends the swim");
    }
    {
        Diver diver;
        diver.tick();
        diver.actors.remove<Swimming>(diver.player);
        diver.input.sprints = false;
        diver.tick();
        check(!diver.actors.all_of<SwimRequest>(diver.player), "a stop from the server is not reported back");
    }
    {
        Diver diver;
        diver.input = {.touchesWater = true};
        diver.headroom = Headroom::Crawling;
        diver.tick();
        check(diver.swimming(), "a low flooded gap forces the player to swim");
        diver.tick();
        check(diver.swimming(), "a swimmer in a low gap does not stand up when they stop moving");
    }
    {
        Diver diver;
        diver.tick();
        diver.headroom = Headroom::Sneaking;
        diver.tick();
        check(diver.swimming() && !diver.blocked(), "a swimmer who pushes on passes a sneaking gap");
        diver.input.pushes = false;
        diver.tick();
        check(!diver.swimming() && diver.blocked(), "a swimmer who lets go in a sneaking gap stops");
        check(diver.actors.all_of<ForcedSneak>(diver.player), "they sneak instead");
        diver.input.pushes = true;
        diver.headroom = Headroom::Standing;
        diver.tick();
        check(diver.swimming() && !diver.blocked() && !diver.actors.all_of<ForcedSneak>(diver.player),
              "they swim again in the open");
    }

    std::puts(failures ? "swimming selftest FAILED" : "swimming selftest ok");
    return failures ? 1 : 0;
}
