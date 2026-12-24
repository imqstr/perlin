#include "client/systems/player/component/bedrock/CrawlRequest.hpp"
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/GivenSize.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/bedrock/MovingPlayer.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/bedrock/SpinAttack.hpp"
#include "client/systems/player/component/bedrock/SwimBlocked.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <entt/entity/registry.hpp>

using namespace perlin;
using namespace perlin::movement;

namespace {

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
        EXPECT_FALSE(tunnel.crawling()) << what;
        tunnel.actors.remove<Flag>(tunnel.player);
        tunnel.tick(Headroom::Crawling);
        tunnel.actors.emplace<Flag>(tunnel.player);
        tunnel.tick(Headroom::Crawling);
        EXPECT_FALSE(tunnel.crawling()) << what;
    }
}

TEST(Crawling, LowGapsForceThePlayerDown) {
    Tunnel tunnel;
    tunnel.tick(Headroom::Standing);
    EXPECT_FALSE(tunnel.crawling()) << "a player in the open stands";
    EXPECT_FALSE(tunnel.sneaking());
    tunnel.tick(Headroom::Sneaking);
    EXPECT_FALSE(tunnel.crawling()) << "a sneaking gap forces the player to sneak";
    EXPECT_TRUE(tunnel.sneaking());
    tunnel.tick(Headroom::Crawling);
    EXPECT_TRUE(tunnel.crawling()) << "a low gap forces the player to crawl";
    EXPECT_FALSE(tunnel.sneaking());
    EXPECT_TRUE(tunnel.requested(CrawlRequest::Start)) << "the start is reported to the server";
    tunnel.tick(Headroom::Crawling);
    EXPECT_TRUE(tunnel.crawling()) << "the start is reported once";
    EXPECT_FALSE(tunnel.actors.all_of<CrawlRequest>(tunnel.player));
    tunnel.tick(Headroom::Standing);
    EXPECT_FALSE(tunnel.crawling()) << "the player stands up in the open";
    EXPECT_TRUE(tunnel.requested(CrawlRequest::Stop)) << "the stop is reported to the server";
}

TEST(Crawling, StuckPlayerKeepsCrawling) {
    Tunnel tunnel;
    tunnel.tick(Headroom::None);
    EXPECT_FALSE(tunnel.crawling()) << "a player inside a block does not start to crawl";
    tunnel.tick(Headroom::Crawling);
    tunnel.tick(Headroom::None);
    EXPECT_TRUE(tunnel.crawling()) << "a crawling player who gets stuck keeps crawling";
}

TEST(Crawling, GivenSizeLastsUntilThePoseChanges) {
    Tunnel tunnel;
    tunnel.actors.emplace<GivenSize>(tunnel.player, 0.6f, 1.8f);
    tunnel.tick(Headroom::Standing);
    EXPECT_TRUE(tunnel.actors.all_of<GivenSize>(tunnel.player));
    tunnel.tick(Headroom::Crawling);
    EXPECT_TRUE(tunnel.crawling());
    EXPECT_FALSE(tunnel.actors.all_of<GivenSize>(tunnel.player)) << "a crawling player takes the low size";
}

TEST(Crawling, FloodedGapSwimsInstead) {
    Tunnel tunnel;
    tunnel.actors.emplace<TouchesWater>(tunnel.player);
    tunnel.tick(Headroom::Crawling);
    EXPECT_FALSE(tunnel.crawling()) << "a flooded gap makes the player swim, not crawl";
    EXPECT_TRUE(tunnel.actors.all_of<Swimming>(tunnel.player));
    tunnel.actors.remove<TouchesWater>(tunnel.player);
    tunnel.tick(Headroom::Crawling);
    EXPECT_TRUE(tunnel.crawling()) << "a swimmer who runs out of water in a low gap crawls on";
    EXPECT_FALSE(tunnel.actors.all_of<Swimming>(tunnel.player));
    EXPECT_TRUE(tunnel.actors.all_of<SwimBlocked>(tunnel.player)) << "the gap ends the swim";
}

TEST(Crawling, SpinAttackDoesNotCrawl) {
    Tunnel tunnel;
    tunnel.actors.emplace<SpinAttack>(tunnel.player);
    tunnel.tick(Headroom::Crawling);
    EXPECT_FALSE(tunnel.crawling()) << "a spin attack does not crawl";
}

TEST(Crawling, LowGapsHoldFlyersDownToo) {
    Tunnel tunnel;
    tunnel.actors.emplace<Flying>(tunnel.player);
    tunnel.tick(Headroom::Sneaking);
    EXPECT_TRUE(tunnel.sneaking()) << "taking off under a slab does not stand up into it";
    tunnel.tick(Headroom::Crawling);
    EXPECT_TRUE(tunnel.crawling());
    tunnel.tick(Headroom::Standing);
    EXPECT_FALSE(tunnel.crawling());
    EXPECT_FALSE(tunnel.sneaking());
}

TEST(Crawling, RidingAndGlidingPreventIt) {
    checkFlagPrevents<Passenger>("a passenger does not crawl");
    checkFlagPrevents<Gliding>("a gliding player does not crawl");
}
