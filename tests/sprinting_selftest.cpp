#include "client/systems/player/component/bedrock/MoveAttempt.hpp"
#include "client/systems/player/component/shared/Blind.hpp"
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/shared/Hungry.hpp"
#include "client/systems/player/component/bedrock/ItemUseSlowdown.hpp"
#include "client/systems/player/component/bedrock/MovingPlayer.hpp"
#include "client/systems/player/component/bedrock/SprintRequest.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/bedrock/TouchInput.hpp"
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

    // A player who stands on the ground in the open.
    struct Runner {
        entt::registry actors;
        entt::entity player = spawn(actors, MovingPlayer{});
        physics::State& state = actors.get<physics::State>(player);
        Headroom& headroom = actors.emplace<Headroom>(player, Headroom::Standing);
        float forward = 0.0f;
        bool key = false, sneak = false, jump = false;

        Runner() {
            state.onGround = true;
        }

        void tick(int ticks = 1) {
            for (int i = 0; i < ticks; ++i) {
                actors.get<StickInput>(player).forward = forward;
                actors.get<SprintInput>(player).update(key);
                actors.get<SneakInput>(player).update(sneak);
                actors.get<JumpInput>(player).update(jump);
                ecs::run(bedrockMovement.tick, actors);
            }
        }
        void push(float stick) {
            forward = stick;
            tick();
        }
        void sprint() {
            forward = 1.0f;
            key = true;
            tick();
        }
        void doublePush(int pause) {
            push(1.0f);
            forward = 0.0f;
            tick(pause);
            push(1.0f);
        }
        bool sprinting() const {
            return actors.all_of<Sprinting>(player);
        }
        bool requested(SprintRequest wanted) const {
            const auto* request = actors.try_get<SprintRequest>(player);
            return request && *request == wanted;
        }
    };

    template <class Flag> void checkFlagPrevents(const char* what) {
        Runner runner;
        runner.actors.emplace<Flag>(runner.player);
        runner.sprint();
        check(!runner.sprinting(), what);
    }
}

int main() {
    {
        Runner runner;
        runner.key = true;
        runner.tick();
        check(!runner.sprinting(), "the key alone does not start a sprint");
        runner.push(1.0f);
        check(runner.sprinting(), "running with the key held sprints");
        check(runner.requested(SprintRequest::Start), "the start is reported to the server");
        runner.key = false;
        runner.tick();
        check(runner.sprinting() && !runner.actors.all_of<SprintRequest>(runner.player),
              "the sprint goes on without the key and is reported once");
        runner.push(0.0f);
        check(!runner.sprinting() && runner.requested(SprintRequest::Stop), "stopping ends the sprint");
    }
    {
        Runner runner;
        runner.doublePush(3);
        check(runner.sprinting(), "a double push forward sprints");
        Runner slow;
        slow.doublePush(10);
        check(!slow.sprinting(), "two pushes far apart do not sprint");
        Runner airborne;
        airborne.state.onGround = false;
        airborne.doublePush(3);
        check(!airborne.sprinting(), "a double push in the air does not sprint");
    }
    checkFlagPrevents<Hungry>("a hungry player does not sprint");
    checkFlagPrevents<Blind>("a blind player does not start to sprint");
    checkFlagPrevents<ItemUseSlowdown>("a player who uses an item does not sprint");
    {
        Runner runner;
        runner.sprint();
        runner.actors.emplace<ItemUseSlowdown>(runner.player);
        runner.tick();
        check(!runner.sprinting(), "using an item ends the sprint");
        runner.actors.remove<ItemUseSlowdown>(runner.player);
        runner.tick();
        check(runner.sprinting(), "the held key starts it again afterwards");
    }
    {
        Runner runner;
        runner.sprint();
        runner.actors.emplace<MoveAttempt>(
            runner.player, MoveAttempt{.x = 0.2f, .fromX = static_cast<float>(runner.state.x)});
        runner.tick();
        check(!runner.sprinting(), "running into a wall ends the sprint");
    }
    {
        Runner runner;
        runner.actors.emplace<TouchesWater>(runner.player);
        runner.sprint();
        runner.jump = true;
        runner.tick();
        check(runner.sprinting(), "the jump key counts from the next tick on");
        runner.tick();
        check(!runner.sprinting(), "swimming up ends the sprint");
    }
    {
        Runner runner;
        runner.sprint();
        runner.headroom = Headroom::Crawling;
        runner.tick();
        check(runner.actors.all_of<Crawling>(runner.player) && !runner.sprinting(),
              "a crawling player does not sprint");
        check(runner.requested(SprintRequest::Stop), "the end is reported to the server");
        runner.tick();
        check(!runner.actors.all_of<SprintRequest>(runner.player), "a refused start is not reported");
    }
    {
        Runner runner;
        runner.actors.emplace<TouchInput>(runner.player);
        runner.sprint();
        runner.key = false;
        runner.tick();
        check(!runner.sprinting(), "on touch, releasing the button ends the sprint it started");
        runner.forward = 0.0f;
        runner.tick(10);
        runner.doublePush(3);
        runner.tick();
        check(runner.sprinting(), "on touch, a double push sprints without the button");
    }
    {
        Runner runner;
        runner.sprint();
        runner.actors.remove<Sprinting>(runner.player);
        runner.push(0.0f);
        check(!runner.actors.all_of<SprintRequest>(runner.player),
              "a stop from the server is not reported back");
    }

    std::puts(failures ? "sprinting selftest FAILED" : "sprinting selftest ok");
    return failures ? 1 : 0;
}
