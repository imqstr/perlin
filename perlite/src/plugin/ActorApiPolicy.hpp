#pragma once
#include <cmath>
#include <string_view>
#include <cstdint>
namespace perlin::server::actorapi {
    inline bool Position(double x, double y, double z, int minY, int maxY) {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::abs(x) <= 29999984.0 &&
               std::abs(z) <= 29999984.0 && y >= minY && y <= maxY + 1.0;
    }
    inline bool Rotation(float yaw, float pitch, float head) {
        return std::isfinite(yaw) && std::isfinite(pitch) && std::isfinite(head) && std::abs(pitch) <= 90.f;
    }
    inline float Angle(float angle) {
        return std::remainder(angle, 360.f);
    }
    inline bool Velocity(double x, double y, double z) {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::abs(x) <= 16 &&
               std::abs(y) <= 16 && std::abs(z) <= 16;
    }
    inline bool Name(std::string_view name) {
        return name.size() <= 256 && name.find('\0') == std::string_view::npos;
    }
    inline bool Projectile(int kind) {
        return kind == 0 || kind == 1 || kind == 2 || kind == 3 || kind == 4 || kind == 5 || kind == 7 ||
               kind == 8 || kind == 11;
    }
    inline bool Vitals(float hp, float maxHp) {
        return std::isfinite(hp) && std::isfinite(maxHp) && maxHp >= 1 && maxHp <= 2048 && hp >= 0 &&
               hp <= maxHp;
    }
}
