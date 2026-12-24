#include "client/systems/player/system/bedrock/travel/PoseSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"

#include <cmath>

namespace perlin::movement {
    void takePose(Query<ReadWrite<physics::State>, Has<Travelling>,
                        Maybe<Crawling, Flying, ForcedSneak, Gliding, SneakInput, Swimming>>
                      actors) {
        for (const auto [actor, state] : actors.each()) {
            const bool flies = actors.has<Flying>(actor);
            state.crawling = actors.has<Crawling>(actor) && !flies;
            state.swimming = swims(actors, actor) && !flies;
            state.gliding = actors.has<Gliding>(actor) && !flies;
            const auto height = static_cast<float>(state.Height(crouches(actors, actor)));
            if (state.collisionHeight != height) {
                state.collisionHeight = height;
                state.hasBox = false;
            }
        }
    }

    void lowerEyes(Query<Read<physics::State>, ReadWrite<EyeLevel>, Has<Travelling>,
                         Maybe<Flying, ForcedSneak, SneakInput>>
                       actors) {
        constexpr auto kStand = static_cast<float>(physics::kStandEye);
        for (const auto [actor, state, eyes] : actors.each()) {
            const double height = state.HorizontalPose()    ? physics::kCrawlEye
                                  : crouches(actors, actor) ? physics::kSneakEye
                                                            : physics::kStandEye;
            eyes.Tick(kStand - static_cast<float>(height), true);
        }
    }

    void lieDownToSwim(
        Query<Read<physics::State>, ReadWrite<SwimAmount>, Has<Travelling>, Maybe<Gliding, Swimming>>
            actors) {
        for (const auto [actor, state, amount] : actors.each()) {
            amount.value = swims(actors, actor) || state.crawling ? std::fmin(amount.value + 0.1f, 1.0f)
                                                                  : std::fmax(amount.value - 0.1f, 0.0f);
        }
    }
}
