#include "client/systems/player/system/bedrock/TravelInputSystem.hpp"

#include <utility>

namespace perlin::movement {
    void prepareTravel(
        Query<ReadWrite<physics::Input>, Read<physics::MoveVector>, Read<Look>, Read<LookHeight>,
              Read<JumpInput>, Read<SneakInput>,
              Maybe<Crawling, Flying, ForcedSneak, Gliding, HeadInWater, Spectator, Sprinting, Swimming>>
            actors) {
        for (const auto [actor, input, move, look, height, jump, sneak] : actors.each()) {
            const auto* glide = actors.find<Gliding>(actor);
            const bool flying = actors.has<Flying>(actor);
            input.forward = move.forward;
            input.strafe = move.strafe;
            input.pitch = -look.pitch;
            input.lookY = height.y;
            input.jump = jump.held;
            input.sneak = sneak.held;
            input.sprint = actors.has<Sprinting>(actor);
            input.crawl = actors.has<Crawling>(actor);
            input.forceCrouch = actors.has<ForcedSneak>(actor);
            input.gliding = glide != nullptr;
            input.glideLift = glide && glide->lifting;
            input.swimming = actors.has<Swimming>(actor) && !glide;
            input.headInWater = actors.has<HeadInWater>(actor);
            input.flyToggled = std::exchange(input.flying, flying) != flying;
            input.flyUp = flying && jump.held;
            input.flyDown = flying && sneak.held;
            input.noClip = flying && actors.has<Spectator>(actor);
        }
    }
}
