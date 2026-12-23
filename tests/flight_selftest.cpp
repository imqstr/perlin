#include "client/systems/player/component/bedrock/FlightForbidden.hpp"
#include "client/systems/player/component/shared/FlightRequest.hpp"
#include "client/systems/player/component/shared/FlightToggleEnabled.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"
#include "client/systems/player/system/java/MovementTick.hpp"

#include <cstdio>
#include <entt/entity/registry.hpp>

using namespace perlin::movement;

namespace {
    using perlin::java::Version;
    constexpr Version javaVersions[]{Version::Release189, Version::Release1122, Version::Release1201};

    int failures = 0;

    void check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }

    // A player in creative mode.
    struct Creative {
        entt::registry actors;
        entt::entity player = actors.create();
        const MovementSystems& systems;

        explicit Creative(const MovementSystems& systems = bedrockMovement) : systems(systems) {
            actors.emplace<FlightToggleEnabled>(player);
            actors.ctx().insert_or_assign(JavaTerrain{nullptr});
        }

        void tick(JumpInput jump = {}) {
            actors.clear<FlightRequest>();
            actors.emplace_or_replace<JumpInput>(player, jump);
            perlin::ecs::run(systems.tick, actors);
        }
        void press() {
            tick({.held = true, .pressed = true});
        }
        void wait(int ticks) {
            for (int i = 0; i < ticks; ++i) {
                tick();
            }
        }
        void doubleJump() {
            press();
            press();
        }
        bool flying() const {
            return actors.all_of<Flying>(player);
        }
        bool requested(FlightRequest wanted) const {
            const auto* request = actors.try_get<FlightRequest>(player);
            return request && *request == wanted;
        }
    };

    void checkDoubleJump(const MovementSystems& systems) {
        {
            Creative creative(systems);
            creative.press();
            check(!creative.flying(), "one jump does not start to fly");
            creative.wait(5);
            creative.press();
            check(creative.flying(), "a second jump in time starts to fly");
            check(creative.requested(FlightRequest::Start), "the start is reported to the server");
            creative.press();
            check(creative.flying(), "the jump after a toggle is a first jump again");
            creative.press();
            check(!creative.flying(), "the next double jump stops the flight");
            check(creative.requested(FlightRequest::Stop), "the stop is reported to the server");
        }
        {
            Creative creative(systems);
            creative.press();
            creative.wait(6);
            creative.press();
            check(!creative.flying(), "a late second jump does not start to fly");
            creative.press();
            check(creative.flying(), "a late jump counts as a new first jump");
        }
        {
            Creative creative(systems);
            creative.press();
            creative.tick({.held = true});
            check(!creative.flying(), "holding the key is not a second jump");
        }
        {
            Creative creative(systems);
            creative.actors.remove<FlightToggleEnabled>(creative.player);
            creative.doubleJump();
            check(!creative.flying(), "a double jump needs the ability to fly");
        }
    }
}

int main() {
    checkDoubleJump(bedrockMovement);
    for (const auto version : javaVersions) {
        checkDoubleJump(javaMovement(version));
    }
    {
        Creative creative;
        creative.actors.emplace<Spectator>(creative.player);
        perlin::ecs::run(creative.systems.permission, creative.actors);
        check(creative.flying(), "a spectator always flies");
        check(creative.requested(FlightRequest::Start), "a flight that the server did not start is reported");
        creative.actors.clear<FlightRequest>();
        perlin::ecs::run(creative.systems.permission, creative.actors);
        check(!creative.actors.all_of<FlightRequest>(creative.player), "a flying spectator reports nothing");
        creative.actors.emplace<FlightForbidden>(creative.player);
        perlin::ecs::run(creative.systems.permission, creative.actors);
        check(creative.flying(), "a spectator needs no permission");
        creative.actors.remove<Spectator>(creative.player);
        perlin::ecs::run(creative.systems.permission, creative.actors);
        check(!creative.flying(), "losing the permission ends the flight");
        check(creative.requested(FlightRequest::Stop), "a stop that the server did not make is reported");
    }
    {
        Creative creative;
        creative.doubleJump();
        creative.actors.remove<Flying>(creative.player);
        creative.tick();
        perlin::ecs::run(creative.systems.permission, creative.actors);
        check(!creative.actors.all_of<FlightRequest>(creative.player),
              "a stop from the server is not reported back");
    }

    for (const auto version : javaVersions) {
        Creative creative(javaMovement(version));
        creative.doubleJump();
        creative.actors.emplace<FlightForbidden>(creative.player);
        perlin::ecs::run(creative.systems.permission, creative.actors);
        check(creative.flying(), "a Java client leaves the end of the flight to the server");
    }

    std::puts(failures ? "flight selftest FAILED" : "flight selftest ok");
    return failures ? 1 : 0;
}
