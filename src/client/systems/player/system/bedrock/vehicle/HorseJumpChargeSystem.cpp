#include "client/systems/player/system/bedrock/vehicle/HorseJumpChargeSystem.hpp"

#include <cmath>

namespace perlin::movement::vehicle {
    namespace {
        constexpr int32_t kRestTicks = 10;

        float powerAfter(int32_t ticks) {
            return ticks > 8 ? (2.0f / static_cast<float>(ticks - 8)) * 0.1f + 0.8f
                             : static_cast<float>(ticks + 1) * 0.1f;
        }

        float scaleOf(int32_t percent) {
            return percent < 90 ? (static_cast<float>(percent) * 0.4f) / 90.0f + 0.4f : 1.0f;
        }
    }

    void chargeHorseJumps(Query<ReadWrite<JumpCharge>, Read<RiderInput>> horses, Change<PendingJump> jumps) {
        for (const auto [horse, charge, rider] : horses.each()) {
            if (charge.ticks < 0 && ++charge.ticks == 0) {
                charge.power = 0.0f;
            }
            if (charge.held && rider.jump) {
                charge.power = powerAfter(charge.ticks++);
            } else if (charge.held) {
                charge.ticks = -kRestTicks;
                const int32_t percent = static_cast<int32_t>(std::floor(charge.power * 100.0f));
                if (percent >= 0) {
                    jumps.put(horse, {scaleOf(percent)});
                }
            }
            charge.held = rider.jump;
        }
    }
}
