#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/shared/Hungry.hpp"
#include "client/systems/player/component/bedrock/MovingPlayer.hpp"
#include "client/systems/player/component/bedrock/OpenAbove.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/bedrock/SwimBlocked.hpp"
#include "client/systems/player/component/bedrock/SwimRequest.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"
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
        entt::entity player = spawn(actors, MovingPlayer{});
        physics::State& state = actors.get<physics::State>(player);
        Headroom& headroom = actors.emplace<Headroom>(player, Headroom::Standing);
        StickInput& stick = actors.get<StickInput>(player);

        Diver() {
            state.inWater = true;
            stick.forward = 1.0f;
            holdSprint(true);
            actors.emplace<TouchesWater>(player);
            actors.emplace<HeadInWater>(player);
        }

        void holdSprint(bool held) {
            actors.get<SprintInput>(player).update(held);
        }
        void lookUp() {
            actors.get<Look>(player).pitch = 60.0f;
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

    template <class Setup> void checkNeeds(Setup without, const char* what) {
        Diver diver;
        without(diver);
        diver.tick();
        check(!diver.swimming(), what);
    }

    template <class Event> void checkEnds(Event event, const char* what) {
        Diver diver;
        diver.tick();
        event(diver);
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
        diver.holdSprint(false);
        diver.actors.remove<HeadInWater>(diver.player);
        diver.tick();
        check(diver.swimming(), "a swimmer who surfaces keeps swimming while they move");
    }
    checkNeeds(
        [](Diver& diver) {
            diver.actors.remove<HeadInWater>(diver.player);
        },
        "wading does not start to swim");
    checkNeeds(
        [](Diver& diver) {
            diver.holdSprint(false);
        },
        "sinking does not start to swim");
    checkNeeds(
        [](Diver& diver) {
            diver.lookUp();
            diver.actors.emplace<OpenAbove>(diver.player);
        },
        "looking up at the surface does not start to swim");
    {
        Diver diver;
        diver.lookUp();
        diver.tick();
        check(diver.swimming(), "looking up in deep water starts to swim");
    }
    checkEnds(
        [](Diver& diver) {
            diver.stick.forward = 0.0f;
        },
        "a swimmer who stops moving stands up");
    checkEnds(
        [](Diver& diver) {
            diver.actors.remove<TouchesWater>(diver.player);
        },
        "leaving the water ends the swim");
    checkEnds(
        [](Diver& diver) {
            diver.actors.emplace<Hungry>(diver.player);
        },
        "a hungry swimmer stands up");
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
        diver.actors.remove<HeadInWater>(diver.player);
        diver.tick();
        check(!diver.actors.all_of<SwimRequest>(diver.player), "a stop from the server is not reported back");
    }
    {
        Diver diver;
        diver.actors.remove<HeadInWater>(diver.player);
        diver.stick.forward = 0.0f;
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
        diver.stick.forward = 0.0f;
        diver.tick();
        check(!diver.swimming() && diver.blocked(), "a swimmer who lets go in a sneaking gap stops");
        check(diver.actors.all_of<ForcedSneak>(diver.player), "they sneak instead");
        diver.stick.forward = 1.0f;
        diver.headroom = Headroom::Standing;
        diver.tick();
        check(diver.swimming() && !diver.blocked() && !diver.actors.all_of<ForcedSneak>(diver.player),
              "they swim again in the open");
    }

    std::puts(failures ? "swimming selftest FAILED" : "swimming selftest ok");
    return failures ? 1 : 0;
}
