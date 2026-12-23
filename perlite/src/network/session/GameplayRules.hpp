#pragma once
#include <algorithm>
#include <cmath>
#include <optional>

namespace perlin::server::gameplay {
    template <class Solid> std::optional<double> ItemLanding(double oldY, double newY, Solid&& solid) {
        if (newY >= oldY)
            return std::nullopt;
        const int first = static_cast<int>(std::ceil(oldY)) - 1;
        const int last = static_cast<int>(std::floor(newY));
        for (int y = first; y >= last; --y)
            if (solid(y))
                return static_cast<double>(y + 1);
        return std::nullopt;
    }
    // Bedrock armor points each remove four percent, independently of hit size.
    inline float ArmorDamageMultiplier(int points, int breachLevel = 0) {
        const float reduction = 0.04f * static_cast<float>(std::clamp(points, 0, 20));
        return 1.0f - reduction * (1.0f - 0.15f * static_cast<float>(std::clamp(breachLevel, 0, 4)));
    }
    inline float ProtectionDamageMultiplier(int epf) {
        return 1.0f - 0.04f * static_cast<float>(std::clamp(epf, 0, 20));
    }
    inline bool MaceSmash(float fall, bool onGround, bool slowFalling) {
        return !onGround && !slowFalling && fall >= 1.5f && std::isfinite(fall);
    }
    inline float MaceSmashBonus(float fall, int density) {
        if (!MaceSmash(fall, false, false))
            return 0.0f;
        return 4.0f * std::min(fall, 3.0f) + 2.0f * std::clamp(fall - 3.0f, 0.0f, 5.0f) +
               std::max(0.0f, fall - 8.0f) + 0.5f * static_cast<float>(std::max(0, density)) * fall;
    }
    inline bool SprintIntent(bool previous, bool start, bool stop, bool level, bool moving) {
        return !stop && (start || level || (previous && moving));
    }
    inline bool CanSprint(int food, int gameMode, bool dead, bool sneaking, bool swimming) {
        return !dead && (!sneaking || swimming) && (gameMode == 1 || gameMode == 6 || food > 6);
    }
    inline float MovementSpeed(bool sprinting, int speedLevel, int slownessLevel) {
        const float speed = 0.1f * (sprinting ? 1.3f : 1.0f);
        return speed * (1.0f + 0.2f * std::max(0, speedLevel)) *
               std::max(0.0f, 1.0f - 0.15f * std::max(0, slownessLevel));
    }
}
