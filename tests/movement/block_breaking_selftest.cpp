#include "client/systems/player/component/bedrock/interaction/AimedBlock.hpp"
#include "client/systems/player/component/bedrock/interaction/AttackInput.hpp"
#include "client/systems/player/component/bedrock/interaction/BlockReplaced.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakClock.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakDelay.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakingBlock.hpp"
#include "client/systems/player/component/bedrock/interaction/MiningSpeed.hpp"
#include "client/systems/player/component/bedrock/interaction/MiningStep.hpp"
#include "client/systems/player/component/bedrock/interaction/StartBreakRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/StopBreakRequest.hpp"
#include "client/systems/player/system/bedrock/interaction/BlockBreakTick.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <entt/entity/handle.hpp>
#include <entt/entity/registry.hpp>
#include <optional>
#include <vector>

using namespace perlin;
using namespace perlin::interaction;

namespace {

    // A player in front of a row of equal blocks.
    struct Miner {
        entt::registry actors;
        entt::entity self = actors.create();
        entt::handle player{actors, self};
        MiningSpeed speed;
        bool serverCounts = true;
        int starts = 0, steps = 0, broken = 0;
        std::vector<StopBreakRequest> stops;

        explicit Miner(float perTick, bool instant = false) : speed{perTick, instant} {
            player.emplace<BreakClock>();
            aim(0);
        }

        void aim(int x, int face = 1) {
            player.emplace_or_replace<AimedBlock>(glm::ivec3{x, 64, 0}, face);
        }
        void frame(bool held, double seconds = BreakClock::kTick) {
            player.emplace_or_replace<AttackInput>(held, false);
            player.get<BreakClock>().elapsed += seconds;
            ecs::run(bedrockBlockBreaking.stop, actors);
            if (const auto* request = player.try_get<StopBreakRequest>()) {
                stops.push_back(*request);
                ecs::run(stopBreak, actors);
                player.remove<BlockReplaced>();
                if (stops.back() == StopBreakRequest::Replaced) {
                    return;
                }
            }
            ecs::run(bedrockBlockBreaking.start, actors);
            if (auto* request = player.try_get<StartBreakRequest>()) {
                ++starts;
                request->startsAtZero = serverCounts && speed.perTick < BreakingBlock::kBroken;
                player.emplace_or_replace<MiningSpeed>(speed);
                ecs::run(startBreak, actors);
            }
            while (player.all_of<BreakingBlock>() && player.get<BreakClock>().elapsed >= BreakClock::kTick) {
                ecs::run(bedrockBlockBreaking.mine, actors);
                ++steps;
                if (player.get<MiningStep>().finished) {
                    ++broken;
                    aim(player.get<AimedBlock>().cell.x + 1);
                }
            }
        }
        void hold(int frames) {
            for (int i = 0; i < frames; ++i) {
                frame(true);
            }
        }
        bool breaking() const {
            return player.all_of<BreakingBlock>();
        }
    };

    TEST(BlockBreaking, HoldingMinesBlockAfterBlock) {
        Miner miner(0.1f);
        miner.frame(false);
        EXPECT_FALSE(miner.breaking()) << "an idle button breaks nothing";
        EXPECT_EQ(miner.starts, 0);
        miner.frame(true, 2.0);
        EXPECT_TRUE(miner.breaking()) << "the time before the click does not mine";
        EXPECT_EQ(miner.steps, 0);
        miner.hold(9);
        EXPECT_TRUE(miner.breaking()) << "one hit per tick";
        EXPECT_EQ(miner.player.get<BreakingBlock>().hits, 9);
        miner.hold(1);
        EXPECT_EQ(miner.broken, 1) << "ten tenths break the block";
        EXPECT_FALSE(miner.breaking());
        miner.hold(4);
        EXPECT_EQ(miner.starts, 1) << "the next block waits five ticks";
        miner.hold(1);
        EXPECT_EQ(miner.starts, 2) << "the held button starts on the next block";
    }

    TEST(BlockBreaking, FirstTickCountsWithoutServerCounting) {
        Miner miner(0.1f);
        miner.serverCounts = false;
        miner.frame(true, 2.0);
        EXPECT_EQ(miner.steps, 1) << "the first tick counts when the server does not count";
    }

    TEST(BlockBreaking, FastAndInstantBlocksChain) {
        Miner fast(1.0f);
        fast.frame(true, 2.0);
        fast.hold(5);
        EXPECT_EQ(fast.broken, 6) << "blocks that take one tick chain";
        fast.frame(true, 0.01);
        EXPECT_EQ(fast.broken, 6) << "a short frame does not break another block";

        Miner instant(1.0f, true);
        instant.frame(true, 0.0);
        EXPECT_EQ(instant.broken, 1) << "a block without hardness breaks on the click";
        instant.hold(4);
        EXPECT_EQ(instant.broken, 1) << "the next one waits";
        instant.hold(1);
        EXPECT_EQ(instant.broken, 2) << "and then breaks";
    }

    TEST(BlockBreaking, ReleasingOrTurningAborts) {
        Miner released(0.1f);
        released.hold(4);
        released.frame(false);
        EXPECT_FALSE(released.breaking()) << "letting go aborts the break";
        EXPECT_EQ(released.stops, std::vector{StopBreakRequest::Abort});
        released.frame(false);
        EXPECT_EQ(released.stops.size(), 1) << "a break is aborted once";
        released.frame(true);
        EXPECT_EQ(released.player.get<BreakingBlock>().progress, 0.0f) << "a new break starts from zero";

        Miner turned(0.1f);
        turned.hold(4);
        turned.aim(0, 3);
        turned.hold(1);
        EXPECT_TRUE(turned.stops.empty()) << "another face of the block continues the break";
        turned.aim(5);
        turned.hold(1);
        EXPECT_EQ(turned.stops.size(), 1)
            << "another block aborts the old break and starts in the same frame";
        EXPECT_EQ(turned.player.get<BreakingBlock>().cell.x, 5);
        turned.player.remove<AimedBlock>();
        turned.hold(1);
        EXPECT_FALSE(turned.breaking()) << "looking away aborts the break";
        EXPECT_EQ(turned.stops.size(), 2);
    }

    TEST(BlockBreaking, ReplacedBlockEndsTheBreak) {
        Miner miner(0.1f);
        miner.hold(4);
        miner.player.emplace<BlockReplaced>();
        miner.aim(1);
        miner.hold(1);
        EXPECT_FALSE(miner.breaking()) << "a replaced block ends the break";
        EXPECT_EQ(miner.stops, std::vector{StopBreakRequest::Replaced});
        miner.hold(4);
        EXPECT_EQ(miner.starts, 1) << "the block behind it is not mined at once";
        miner.frame(false);
        miner.frame(true);
        EXPECT_EQ(miner.starts, 2) << "a new click does not wait";
    }
}
