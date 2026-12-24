#include "client/systems/player/system/bedrock/interaction/UsePressSystem.hpp"

namespace perlin::interaction {
    void requestPressedUse(
        Query<Read<UseInput>, Read<UseClock>, Has<StartsOnPress>, Without<UsingItem, UseNeedsRelease>> ready,
        Change<PressAnswered> answered, Change<UseRequest> requests) {
        answered.clear();
        for (const auto [actor, input, clock] : ready.each()) {
            if (input.held && input.pressed && clock.airUseReady()) {
                requests.put(actor, {.inAir = true});
            }
        }
    }
}
