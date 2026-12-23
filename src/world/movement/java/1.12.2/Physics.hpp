#pragma once
#include "world/movement/java/1.8.9/Physics.hpp"

namespace perlin::physics::java1122 {
    constexpr float kSneakHeight = 1.65f;
    constexpr float kElytraHeight = .6f;
    constexpr float kSleepingHeight = .2f;

    inline float EyeHeight(const State& s, bool sneak, bool asleep, bool gliding) {
        if (asleep)
            return .2f;
        if (sneak || s.collisionHeight == kSneakHeight)
            return 1.62f - .08f;
        if (gliding || s.collisionHeight == kElytraHeight)
            return .4f;
        return 1.62f;
    }
    template <class W>
    inline bool ResizePose(State& s, const W& world, bool sneak, bool asleep, bool gliding) {
        const float height = gliding  ? kElytraHeight
                             : asleep ? kSleepingHeight
                             : sneak  ? kSneakHeight
                                      : float(java189::kHeight);
        const float width = asleep && !gliding ? .2f : .6f;
        const auto old = java189::Body(s);
        if (s.collisionHeight == height && s.hasBox)
            return true;
        // The reference tests a candidate anchored at the old box's minimum;
        // the actual size setter then centers it on the current player position.
        const Box candidate{old.x0, old.y0, old.z0, old.x0 + width, old.y0 + height, old.z0 + width};
        if (java189::AnyCollision(world, candidate))
            return false;
        const double half = double(width) / 2;
        s.box = {s.x - half, s.y, s.z - half, s.x + half, s.y + height, s.z + half};
        s.hasBox = true;
        s.collisionHeight = height;
        return true;
    }
}
