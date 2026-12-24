#include "client/systems/player/component/bedrock/interaction/CrossbowCharged.hpp"
#include "client/systems/player/component/bedrock/interaction/EndUseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/HeldItem.hpp"
#include "client/systems/player/component/bedrock/interaction/PressAnswered.hpp"
#include "client/systems/player/component/bedrock/interaction/RepeatingUse.hpp"
#include "client/systems/player/component/bedrock/interaction/ServerStoppedUse.hpp"
#include "client/systems/player/component/bedrock/interaction/StartUseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/StartsOnPress.hpp"
#include "client/systems/player/component/bedrock/interaction/UseClock.hpp"
#include "client/systems/player/component/bedrock/interaction/UseFinished.hpp"
#include "client/systems/player/component/bedrock/interaction/UseInput.hpp"
#include "client/systems/player/component/bedrock/interaction/UseNeedsRelease.hpp"
#include "client/systems/player/component/bedrock/interaction/UseRequest.hpp"
#include "client/systems/player/component/bedrock/interaction/UseTarget.hpp"
#include "client/systems/player/system/bedrock/interaction/ItemUseTick.hpp"

#include <cstdio>
#include <entt/entity/handle.hpp>
#include <entt/entity/registry.hpp>
#include <optional>
#include <string>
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

    // A player with an item in the hand. Like the session, it answers the requests of each list.
    struct Hands {
        entt::registry actors;
        entt::entity self = actors.create();
        entt::handle player{actors, self};
        uint64_t tick = 100;
        int duration = 32;
        bool oncePerPress = false;
        bool throwable = false;
        std::vector<EndUseRequest> ends;
        int airUses = 0, clicks = 0;

        Hands() {
            hold("minecraft:apple");
            player.emplace<StartsOnPress>();
            player.emplace<UseTarget>();
            player.emplace<UseClock>();
        }

        void hold(std::string name, int slot = 0, Hand hand = Hand::Main) {
            player.emplace_or_replace<HeldItem>(std::move(name), slot, hand);
        }
        void run(std::span<const ecs::System> systems) {
            ecs::run(systems, actors);
        }
        void end() {
            if (const auto* request = player.try_get<EndUseRequest>()) {
                ends.push_back(*request);
            }
            run(endUse);
        }
        std::optional<UseRequest> answer() {
            const auto* request = player.try_get<UseRequest>();
            if (!request) {
                return std::nullopt;
            }
            const UseRequest taken = *request;
            player.remove<UseRequest>();
            if (taken.inAir) {
                ++airUses;
                player.remove<RepeatingUse>();
                player.get<UseClock>().delayAirUse();
                if (throwable) {
                    player.emplace<RepeatingUse>();
                } else {
                    start();
                }
            }
            return taken;
        }
        void start(std::optional<glm::ivec3> brushed = std::nullopt) {
            player.emplace_or_replace<StartUseRequest>(
                UsingItem{player.get<HeldItem>(), tick, duration, oncePerPress, brushed});
            run(startUse);
        }
        // One frame of 50 ms with one tick of movement in it.
        void frame(bool held, bool pressed = false) {
            player.emplace_or_replace<UseInput>(held, pressed);
            auto& clock = player.get<UseClock>();
            clock.tick = tick;
            clock.frame += std::chrono::milliseconds(50);
            run(settleUse);
            end();
            run(bedrockItemUse.beforeMovement);
            if (answer()) {
                player.emplace_or_replace<PressAnswered>();
            }
            end();
            ++tick;
            player.get<UseClock>().sinceUse += 0.05;
            run(settleUse);
            end();
            run(bedrockItemUse.afterAim);
            end();
            run(bedrockItemUse.click);
            if (const auto request = answer(); request && request->click) {
                ++clicks;
            }
            run(bedrockItemUse.release);
            end();
        }
        void holdFor(int frames) {
            for (int i = 0; i < frames; ++i) {
                frame(true);
            }
        }
        bool isUsing() const {
            return player.all_of<UsingItem>();
        }
    };

    void eating() {
        Hands hands;
        hands.frame(false);
        check(!hands.isUsing() && hands.airUses == 0, "an idle button uses nothing");
        hands.frame(true, true);
        check(hands.isUsing() && hands.airUses == 1 && hands.clicks == 0,
              "a press starts the use once, before the movement");
        hands.holdFor(31);
        check(hands.isUsing() && hands.airUses == 1, "food is still eaten after 31 ticks");
        hands.frame(true);
        check(hands.ends == std::vector{EndUseRequest::Complete}, "food is eaten after 32 ticks");
        check(hands.isUsing() && hands.airUses == 2, "the held button starts the next piece");
        check(hands.player.get<UsingItem>().ticks(hands.tick) == 0, "the next piece has its own clock");
        hands.frame(false);
        check(!hands.isUsing() && hands.ends.back() == EndUseRequest::Release, "letting go releases the use");
        hands.frame(false);
        check(hands.ends.size() == 2, "a use is released once");
        check(!hands.player.any_of<UseFinished, UseNeedsRelease, RepeatingUse>(),
              "nothing is remembered after the release");
    }

    void changingTheItem() {
        Hands hands;
        hands.frame(true, true);
        hands.hold("minecraft:apple", 1);
        hands.frame(true);
        check(!hands.isUsing() && hands.ends == std::vector{EndUseRequest::Cancel},
              "another slot cancels the use without a release");
        hands.holdFor(10);
        check(hands.airUses == 1, "a held button does not continue in another slot");

        Hands offhand;
        offhand.hold("minecraft:shield", 0, Hand::Off);
        offhand.duration = kUseUntilReleased;
        offhand.frame(true, true);
        offhand.hold("minecraft:shield", 3, Hand::Off);
        offhand.holdFor(100);
        check(offhand.isUsing(), "the hotbar selection does not lower a shield in the other hand");

        Hands finished;
        finished.duration = 1;
        finished.player.remove<StartsOnPress>();
        finished.frame(true, true);
        finished.holdFor(2);
        check(finished.player.all_of<UseFinished>(), "a finished use waits for the held button");
        finished.hold("");
        finished.holdFor(10);
        check(finished.airUses == 1 && !finished.player.all_of<UseFinished>(),
              "an empty hand forgets the finished use");
    }

    void serverStop() {
        Hands hands;
        hands.frame(true, true);
        hands.holdFor(4);
        hands.player.emplace<ServerStoppedUse>();
        hands.frame(true);
        check(hands.ends == std::vector{EndUseRequest::ServerStop},
              "the server ends a use without a release");
        check(hands.airUses == 2 && hands.isUsing(), "the held button starts again after a server stop");

        Hands fresh;
        fresh.player.emplace<ServerStoppedUse>();
        fresh.frame(true, true);
        check(fresh.isUsing(), "a stop received before the press does not end the new use");
        fresh.frame(true);
        check(fresh.isUsing(), "a stop is only heard once");

        Hands spear;
        spear.duration = kUseUntilReleased;
        spear.oncePerPress = true;
        spear.frame(true, true);
        spear.holdFor(4);
        spear.player.emplace<ServerStoppedUse>();
        spear.holdFor(10);
        check(!spear.isUsing() && spear.airUses == 1, "a stopped spear waits for a new press");
        spear.frame(false);
        spear.frame(true, true);
        check(spear.isUsing(), "a new press raises the spear again");
    }

    void crossbow() {
        Hands hands;
        hands.player.remove<StartsOnPress>();
        hands.duration = 25;
        hands.frame(true, true);
        check(hands.isUsing() && hands.clicks == 1, "a crossbow loads after the click on the aimed block");
        hands.player.emplace<CrossbowCharged>();
        hands.frame(true);
        check(hands.isUsing(), "the loaded crossbow does not end the use early");
        hands.holdFor(40);
        check(!hands.isUsing() && hands.airUses == 1, "the press that loaded a crossbow does not fire it");
        hands.frame(false);
        hands.frame(true, true);
        check(hands.airUses == 2, "a new press fires it");

        Hands instant;
        instant.player.remove<StartsOnPress>();
        instant.duration = 0;
        instant.frame(true, true);
        instant.frame(true);
        check(instant.ends == std::vector{EndUseRequest::Complete}, "a use without a duration ends at once");

        Hands endless;
        endless.duration = -5;
        endless.frame(true, true);
        endless.holdFor(200);
        check(endless.isUsing(), "a negative duration waits for the release");
    }

    void throwing() {
        Hands hands;
        hands.player.remove<StartsOnPress>();
        hands.throwable = true;
        hands.frame(true, true);
        hands.holdFor(3);
        check(hands.airUses == 1, "a held throw waits 200 ms");
        hands.frame(true);
        check(hands.airUses == 2, "a held button keeps throwing");
        hands.player.get<UseTarget>().use = blockuse::Use::Interact;
        hands.holdFor(8);
        check(hands.airUses == 2 && hands.clicks == 1, "a held throw does not click the block in front");
        hands.frame(false);
        check(!hands.player.all_of<RepeatingUse>(), "letting go ends the throwing");
        hands.player.get<UseTarget>().use = blockuse::Use::Nothing;
        hands.frame(true, true);
        hands.hold("");
        hands.holdFor(8);
        check(hands.airUses == 3, "an empty hand ends the throwing");
    }

    void clicking() {
        Hands hands;
        hands.player.remove<StartsOnPress>();
        hands.throwable = true;
        hands.player.get<UseTarget>().use = blockuse::Use::Interact;
        hands.frame(true, true);
        hands.holdFor(20);
        check(hands.clicks == 1 && hands.airUses == 0, "a held button opens a block once");

        Hands builder;
        builder.player.remove<StartsOnPress>();
        builder.player.get<UseTarget>() = {.use = blockuse::Use::Place, .buildDue = false};
        builder.frame(true, true);
        builder.holdFor(20);
        check(builder.clicks == 1, "building repeats only when the next block is due");
        builder.player.get<UseTarget>().buildDue = true;
        builder.holdFor(3);
        check(builder.clicks == 4, "a due block is placed in every frame");
        builder.player.get<UseTarget>().use = blockuse::Use::Nothing;
        builder.player.get<UseTarget>().insidePlayer = true;
        builder.frame(true, true);
        check(builder.airUses == 0, "a block that would hit the player is not used in the air");
    }

    void brushing() {
        Hands hands;
        hands.player.remove<StartsOnPress>();
        hands.duration = kUseUntilReleased;
        const glm::ivec3 sand{1, 64, 1};
        hands.player.get<UseTarget>() = {.use = blockuse::Use::Brush, .cell = sand};
        hands.start(sand);
        hands.holdFor(50);
        check(hands.isUsing() && hands.clicks == 0, "the brush works on one block without new clicks");
        hands.player.get<UseTarget>().cell.x = 2;
        hands.frame(true);
        check(!hands.isUsing() && hands.ends == std::vector{EndUseRequest::Release},
              "another block releases the brush");
        hands.holdFor(4);
        check(hands.clicks > 0, "the held brush clicks the next block");
    }

    void quickPress() {
        Hands hands;
        hands.player.remove<StartsOnPress>();
        hands.frame(false, true);
        check(hands.airUses == 1 && hands.ends == std::vector{EndUseRequest::Release} && !hands.isUsing(),
              "a press and release within one frame uses the item and lets it go");
    }

    void answeredPress() {
        Hands hands;
        hands.throwable = true;
        hands.frame(true, true);
        check(hands.airUses == 1 && hands.clicks == 0, "a press that already used the item clicks nothing");
        check(!hands.player.all_of<PressAnswered>(), "the answer belongs to one frame");
    }
}

int main() {
    eating();
    changingTheItem();
    serverStop();
    crossbow();
    throwing();
    clicking();
    brushing();
    quickPress();
    answeredPress();
    std::printf(failures ? "%d checks failed\n" : "item use: ok\n", failures);
    return failures != 0;
}
