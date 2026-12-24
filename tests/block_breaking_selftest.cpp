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

#include <cstdio>
#include <entt/entity/handle.hpp>
#include <entt/entity/registry.hpp>
#include <optional>
#include <vector>

using namespace perlin;
using namespace perlin::interaction;

namespace {
    int failures = 0;

    void check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }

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

    void holding() {
        Miner miner(0.1f);
        miner.frame(false);
        check(!miner.breaking() && miner.starts == 0, "an idle button breaks nothing");
        miner.frame(true, 2.0);
        check(miner.breaking() && miner.steps == 0, "the time before the click does not mine");
        miner.hold(9);
        check(miner.breaking() && miner.player.get<BreakingBlock>().hits == 9, "one hit per tick");
        miner.hold(1);
        check(miner.broken == 1 && !miner.breaking(), "ten tenths break the block");
        miner.hold(4);
        check(miner.starts == 1, "the next block waits five ticks");
        miner.hold(1);
        check(miner.starts == 2, "the held button starts on the next block");
    }

    void clientCountedBreaks() {
        Miner miner(0.1f);
        miner.serverCounts = false;
        miner.frame(true, 2.0);
        check(miner.steps == 1, "the first tick counts when the server does not count");
    }

    void chaining() {
        Miner fast(1.0f);
        fast.frame(true, 2.0);
        fast.hold(5);
        check(fast.broken == 6, "blocks that take one tick chain");
        fast.frame(true, 0.01);
        check(fast.broken == 6, "a short frame does not break another block");

        Miner instant(1.0f, true);
        instant.frame(true, 0.0);
        check(instant.broken == 1, "a block without hardness breaks on the click");
        instant.hold(4);
        check(instant.broken == 1, "the next one waits");
        instant.hold(1);
        check(instant.broken == 2, "and then breaks");
    }

    void stopping() {
        Miner released(0.1f);
        released.hold(4);
        released.frame(false);
        check(!released.breaking() && released.stops == std::vector{StopBreakRequest::Abort},
              "letting go aborts the break");
        released.frame(false);
        check(released.stops.size() == 1, "a break is aborted once");
        released.frame(true);
        check(released.player.get<BreakingBlock>().progress == 0.0f, "a new break starts from zero");

        Miner turned(0.1f);
        turned.hold(4);
        turned.aim(0, 3);
        turned.hold(1);
        check(turned.stops.empty(), "another face of the block continues the break");
        turned.aim(5);
        turned.hold(1);
        check(turned.stops.size() == 1 && turned.player.get<BreakingBlock>().cell.x == 5,
              "another block aborts the old break and starts in the same frame");
        turned.player.remove<AimedBlock>();
        turned.hold(1);
        check(!turned.breaking() && turned.stops.size() == 2, "looking away aborts the break");
    }

    void replacedByServer() {
        Miner miner(0.1f);
        miner.hold(4);
        miner.player.emplace<BlockReplaced>();
        miner.aim(1);
        miner.hold(1);
        check(!miner.breaking() && miner.stops == std::vector{StopBreakRequest::Replaced},
              "a replaced block ends the break");
        miner.hold(4);
        check(miner.starts == 1, "the block behind it is not mined at once");
        miner.frame(false);
        miner.frame(true);
        check(miner.starts == 2, "a new click does not wait");
    }
}

int main() {
    holding();
    clientCountedBreaks();
    chaining();
    stopping();
    replacedByServer();
    std::printf(failures ? "%d checks failed\n" : "block breaking: ok\n", failures);
    return failures != 0;
}
