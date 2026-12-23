#include "client/systems/player/system/GlideSteerSystem.hpp"

#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/Instabuild.hpp"
#include "client/systems/player/component/JumpInput.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement {
    void steerGliding(entt::registry& actors) {
        for (const auto [actor, gliding, jump] : actors.view<Gliding, const JumpInput>().each()) {
            gliding.lifting = jump.held && gliding.hearsJump() && actors.all_of<Instabuild>(actor);
            ++gliding.ticks;
        }
    }
}
