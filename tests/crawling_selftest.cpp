#include "client/systems/player/component/bedrock/CrawlRequest.hpp"
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/bedrock/MovingPlayer.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/bedrock/SpinAttack.hpp"
#include "client/systems/player/component/bedrock/SwimBlocked.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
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

    // A player on dry ground under a ceiling.
    struct Tunnel {
        entt::registry actors;
        entt::entity player = spawn(actors, MovingPlayer{});
        physics::State& state = actors.get<physics::State>(player);

        void tick(Headroom headroom) {
            actors.emplace_or_replace<Headroom>(player, headroom);
            ecs::run(bedrockMovement.tick, actors);
        }
        bool crawling() const {
            return actors.all_of<Crawling>(player);
        }
        bool sneaking() const {
            return actors.all_of<ForcedSneak>(player);
        }
        bool requested(CrawlRequest wanted) const {
            const auto* request = actors.try_get<CrawlRequest>(player);
            return request && *request == wanted;
        }
    };

    template <class Flag> void checkFlagPrevents(const char* what) {
        Tunnel tunnel;
        tunnel.actors.emplace<Flag>(tunnel.player);
        tunnel.tick(Headroom::Crawling);
        check(!tunnel.crawling(), what);
        tunnel.actors.remove<Flag>(tunnel.player);
        tunnel.tick(Headroom::Crawling);
        tunnel.actors.emplace<Flag>(tunnel.player);
        tunnel.tick(Headroom::Crawling);
        check(!tunnel.crawling(), what);
    }
}

int main() {
    {
        Tunnel tunnel;
        tunnel.tick(Headroom::Standing);
        check(!tunnel.crawling() && !tunnel.sneaking(), "a player in the open stands");
        tunnel.tick(Headroom::Sneaking);
        check(!tunnel.crawling() && tunnel.sneaking(), "a sneaking gap forces the player to sneak");
        tunnel.tick(Headroom::Crawling);
        check(tunnel.crawling() && !tunnel.sneaking(), "a low gap forces the player to crawl");
        check(tunnel.requested(CrawlRequest::Start), "the start is reported to the server");
        tunnel.tick(Headroom::Crawling);
        check(tunnel.crawling() && !tunnel.actors.all_of<CrawlRequest>(tunnel.player),
              "the start is reported once");
        tunnel.tick(Headroom::Standing);
        check(!tunnel.crawling(), "the player stands up in the open");
        check(tunnel.requested(CrawlRequest::Stop), "the stop is reported to the server");
    }
    {
        Tunnel tunnel;
        tunnel.tick(Headroom::None);
        check(!tunnel.crawling(), "a player inside a block does not start to crawl");
        tunnel.tick(Headroom::Crawling);
        tunnel.tick(Headroom::None);
        check(tunnel.crawling(), "a crawling player who gets stuck keeps crawling");
    }
    {
        Tunnel tunnel;
        tunnel.state.inWater = true;
        tunnel.tick(Headroom::Crawling);
        check(!tunnel.crawling() && tunnel.actors.all_of<Swimming>(tunnel.player),
              "a flooded gap makes the player swim, not crawl");
        tunnel.state.inWater = false;
        tunnel.tick(Headroom::Crawling);
        check(tunnel.crawling() && !tunnel.actors.all_of<Swimming>(tunnel.player),
              "a swimmer who runs out of water in a low gap crawls on");
        check(tunnel.actors.all_of<SwimBlocked>(tunnel.player), "the gap ends the swim");
    }
    {
        Tunnel tunnel;
        tunnel.actors.emplace<SpinAttack>(tunnel.player);
        tunnel.tick(Headroom::Crawling);
        check(!tunnel.crawling(), "a spin attack does not crawl");
    }
    checkFlagPrevents<Flying>("a flying player does not crawl");
    checkFlagPrevents<Passenger>("a passenger does not crawl");
    checkFlagPrevents<Gliding>("a gliding player does not crawl");

    std::puts(failures ? "crawling selftest FAILED" : "crawling selftest ok");
    return failures ? 1 : 0;
}
