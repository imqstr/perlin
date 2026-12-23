#pragma once
#include "world/inventory/ItemNbt.hpp"
#include <algorithm>
#include <cmath>

namespace perlin::server::fireworks {
    struct Spec {
        int flight = 1, stars = 0;
    };
    inline Spec Read(const ItemStack& rocket) {
        Spec result;
        const auto tag = ItemTag(rocket);
        const auto* data = tag.Find("Fireworks");
        if (!data || data->type != nbt::Compound)
            return result;
        result.flight = static_cast<int>(std::clamp<int64_t>(data->Int("Flight", 1), 0, 3));
        const auto* explosions = data->Find("Explosions");
        if (explosions && explosions->type == nbt::List && explosions->listType == nbt::Compound)
            result.stars = static_cast<int>(std::min<size_t>(7, explosions->list.size()));
        return result;
    }
    // Until measured against BDS, these are conservative approximations of the timed rocket burst.
    inline int Lifetime(Spec s, int a, int b) {
        return 10 * (1 + s.flight) + std::clamp(a, 0, 5) + std::clamp(b, 0, 6);
    }
    inline float Damage(Spec s, double distance) {
        if (s.stars <= 0 || !std::isfinite(distance) || distance >= 5)
            return 0;
        return static_cast<float>((5 + 2 * s.stars) * std::sqrt(std::max(0.0, 1.0 - distance / 5.0)));
    }
}
