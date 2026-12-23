#include "client/systems/player/system/java/HorseJumpSystem.hpp"

namespace perlin::movement {
    void chargeHorseJump(Query<ReadWrite<HorseJump>, Read<JumpInput>, Maybe<JavaVehicle>> riders,
                         Change<HorseJumpRequest> requests) {
        for (const auto [actor, charge, jump] : riders.each()) {
            const auto* vehicle = riders.find<JavaVehicle>(actor);
            if (!vehicle || vehicle->kind != JavaVehicle::Kind::Horse) {
                charge.power = 0.0f;
                continue;
            }
            if (charge.ticks < 0 && ++charge.ticks == 0) {
                charge.power = 0.0f;
            }
            if (jump.released) {
                charge.ticks = -10;
                requests.put(actor, {static_cast<int>(charge.power * 100.0f)});
            } else if (jump.pressed) {
                charge = {};
            } else if (jump.held) {
                ++charge.ticks;
                charge.power = charge.ticks < 10 ? static_cast<float>(charge.ticks) * 0.1f
                                                 : 0.8f + 2.0f / static_cast<float>(charge.ticks - 9) * 0.1f;
            }
        }
    }
}
