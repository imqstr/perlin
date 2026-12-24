#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace perlin::server::projectile_rules {
    inline constexpr double WindRadius = 2.4;
    // Current BDS behavior pack component values (native launch and motion integration still need capture tests).
    inline constexpr double TridentPower = 4.0, TridentGravity = 0.1, WindPower = 1.5,
                            WindLiquidInertia = 1.0;
    inline constexpr float TridentThrowDamage = 8.0f;
    inline constexpr double WindBurstVelocity(int level) {
        return level <= 0 ? 0.0 : 1.2 + 0.55 * (std::clamp(level, 1, 3) - 1);
    }
    // Approximate radial impulse, kept separate from damaging TNT explosions.
    inline std::array<double, 3> WindImpulse(double dx, double dy, double dz, double exposure,
                                             double resistance) {
        const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance >= WindRadius || exposure <= 0)
            return {};
        const double impact = 1.22 * (1 - distance / WindRadius) * std::clamp(exposure, 0.0, 1.0) *
                              (1 - std::clamp(resistance, 0.0, 1.0));
        if (distance < 1e-6)
            return {0, impact, 0};
        return {dx / distance * impact, dy / distance * impact, dz / distance * impact};
    }
    inline double ProtectedDescent(double previousY, double currentY, double launchY) {
        return std::max(0.0, std::min(previousY, launchY) - std::min(currentY, launchY));
    }
    inline float TridentDamage(float base, int impaling, bool wet) {
        return base + (wet ? 2.5f * std::clamp(impaling, 0, 5) : 0.0f);
    }
}
