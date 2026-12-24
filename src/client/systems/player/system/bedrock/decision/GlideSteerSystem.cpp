#include "client/systems/player/system/bedrock/decision/GlideSteerSystem.hpp"

namespace perlin::movement {
    void steerGliding(Query<ReadWrite<Gliding>, Read<JumpInput>, Maybe<Instabuild>> gliders) {
        for (const auto [actor, gliding, jump] : gliders.each()) {
            gliding.lifting = jump.held && gliding.hearsJump() && gliders.has<Instabuild>(actor);
            ++gliding.ticks;
        }
    }
}
