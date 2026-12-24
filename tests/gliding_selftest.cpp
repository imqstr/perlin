#include "client/systems/player/component/shared/ArmorFlyEnabled.hpp"
#include "client/systems/player/component/bedrock/Climbing.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/GlideRequest.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/bedrock/Instabuild.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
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

    // A player in the air who wears a working elytra.
    struct Flight {
        entt::registry actors;
        entt::entity player = actors.create();
        physics::State& state = actors.emplace<physics::State>(player);

        Flight() {
            actors.emplace<ArmorFlyEnabled>(player);
        }

        void tick(JumpInput jump = {}) {
            actors.emplace_or_replace<JumpInput>(player, jump);
            ecs::run(bedrockMovement.tick, actors);
        }
        void press() {
            tick({.held = true, .pressed = true});
        }
        void hold(int ticks) {
            for (int i = 0; i < ticks; ++i) {
                tick({.held = true});
            }
        }
        bool gliding() const {
            return actors.all_of<Gliding>(player);
        }
        bool requested(GlideRequest wanted) const {
            const auto* request = actors.try_get<GlideRequest>(player);
            return request && *request == wanted;
        }
        bool lifting() const {
            const auto* glide = actors.try_get<Gliding>(player);
            return glide && glide->lifting;
        }
    };

    template <class Flag> void checkFlagPrevents(const char* what) {
        Flight flight;
        flight.actors.emplace<Flag>(flight.player);
        flight.press();
        check(!flight.gliding(), what);
        flight.actors.remove<Flag>(flight.player);
        flight.press();
        flight.actors.emplace<Flag>(flight.player);
        flight.tick();
        check(!flight.gliding(), what);
    }
}

int main() {
    {
        Flight flight;
        flight.tick();
        check(!flight.gliding(), "falling alone does not start a glide");
        flight.press();
        check(flight.gliding(), "jumping in the air starts a glide");
        check(flight.requested(GlideRequest::Start), "the start is reported to the server");
        flight.hold(1);
        check(!flight.requested(GlideRequest::Start), "the start is reported once");
    }
    {
        Flight flight;
        flight.press();
        flight.actors.remove<Gliding>(flight.player);
        flight.tick();
        check(!flight.requested(GlideRequest::Stop), "a stop from the server is not reported back");
    }
    {
        Flight flight;
        flight.state.onGround = true;
        flight.press();
        check(!flight.gliding(), "a jump from the ground does not start a glide");
        flight.state.onGround = false;
        flight.hold(1);
        check(!flight.gliding(), "a key held since the ground does not start a glide");
    }
    {
        Flight flight;
        flight.press();
        flight.state.onGround = true;
        flight.tick();
        check(!flight.gliding(), "landing ends the glide");
        check(flight.requested(GlideRequest::Stop), "landing is reported to the server");
        flight.state.onGround = false;
        flight.press();
        flight.state.inWater = true;
        flight.tick();
        check(!flight.gliding(), "water ends the glide");
    }
    {
        Flight flight;
        flight.press();
        flight.hold(9);
        flight.press();
        check(flight.gliding(), "an early second jump is ignored");
        flight.press();
        check(!flight.gliding(), "a later jump ends the glide");
        flight.press();
        check(flight.gliding(), "the next jump starts a new glide");
    }
    {
        Flight flight;
        flight.actors.emplace<Instabuild>(flight.player);
        flight.press();
        flight.hold(10);
        check(!flight.lifting(), "a creative glide does not climb at once");
        flight.press();
        check(flight.gliding() && flight.lifting(), "a creative glider climbs while jump is held");
        flight.tick();
        check(flight.gliding() && !flight.lifting(), "releasing jump stops the climb, not the glide");
    }
    {
        Flight flight;
        flight.press();
        flight.actors.remove<ArmorFlyEnabled>(flight.player);
        flight.tick();
        check(!flight.gliding(), "losing the elytra ends the glide");
        flight.press();
        check(!flight.gliding(), "a glide needs an elytra");
    }
    checkFlagPrevents<Flying>("creative flight and gliding exclude each other");
    checkFlagPrevents<Passenger>("a passenger does not glide");
    checkFlagPrevents<Climbing>("a climbing player does not glide");

    std::puts(failures ? "gliding selftest FAILED" : "gliding selftest ok");
    return failures ? 1 : 0;
}
