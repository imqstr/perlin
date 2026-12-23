#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/bedrock/MovingPlayer.hpp"
#include "client/systems/player/component/bedrock/SneakRequest.hpp"
#include "client/systems/player/component/shared/Sneaking.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"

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

    // A player who walks forward on the ground in the open.
    struct Walker {
        entt::registry actors;
        entt::entity player = spawn(actors, MovingPlayer{});
        Headroom& headroom = actors.emplace<Headroom>(player, Headroom::Standing);

        Walker() {
            actors.get<physics::State>(player).onGround = true;
            actors.get<StickInput>(player).forward = 1.0f;
        }

        void tick(bool key) {
            actors.get<SneakInput>(player).update(key);
            ecs::run(bedrockMovement.tick, actors);
        }
        float speed() const {
            return actors.get<physics::MoveVector>(player).forward;
        }
        bool sneaking() const {
            return actors.all_of<Sneaking>(player);
        }
        bool requested(SneakRequest wanted) const {
            const auto* request = actors.try_get<SneakRequest>(player);
            return request && *request == wanted;
        }
    };
}

int main() {
    {
        Walker walker;
        walker.tick(false);
        check(!walker.sneaking() && walker.speed() == 1.0f, "a walking player moves at full speed");
        walker.tick(true);
        check(walker.sneaking() && walker.requested(SneakRequest::Start),
              "the key starts to sneak and the server hears it");
        check(walker.speed() == 0.3f, "the key slows the player down at once");
        walker.tick(true);
        check(!walker.actors.all_of<SneakRequest>(walker.player), "the start is reported once");
        walker.tick(false);
        check(!walker.sneaking() && walker.requested(SneakRequest::Stop), "releasing the key stands up");
        check(walker.speed() == 0.3f, "the tick that stands up is still slow");
        walker.tick(false);
        check(walker.speed() == 1.0f, "the next one is not");
    }
    {
        Walker walker;
        walker.actors.get<SneakSpeed>(walker.player).swiftSneak = 2;
        walker.tick(true);
        walker.tick(true);
        walker.tick(true);
        check(walker.speed() == 0.6f, "swift sneak speeds up a player who already sneaks");
    }
    {
        Walker walker;
        walker.actors.emplace<TouchesWater>(walker.player);
        walker.tick(true);
        check(walker.speed() == 1.0f, "sneaking does not slow a player down in water");
    }
    {
        Walker walker;
        walker.actors.emplace<Flying>(walker.player);
        walker.tick(true);
        check(!walker.sneaking(), "a flying player descends instead");
    }
    {
        Walker walker;
        walker.headroom = Headroom::Sneaking;
        walker.tick(false);
        check(walker.sneaking(), "a low ceiling makes the player sneak");
        walker.headroom = Headroom::Crawling;
        walker.tick(false);
        check(walker.sneaking() && walker.actors.all_of<Crawling>(walker.player),
              "a crawling player counts as sneaking");
        walker.headroom = Headroom::Standing;
        walker.tick(false);
        check(!walker.sneaking(), "the player stands up in the open");
    }

    std::puts(failures ? "sneaking selftest FAILED" : "sneaking selftest ok");
    return failures ? 1 : 0;
}
