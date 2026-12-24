#pragma once
#include <cmath>
#include <cstdint>
#include <string>

namespace perlin::entity {
    // Only the local skeleton is sampled. World movement and body rotation
    // still use the current interpolated view on every draw.
    inline bool SamePoseSample(uint64_t id, double distanceSquared, double previous, double now) {
        if (distanceSquared <= 6 * 6 || now < previous)
            return false;
        const double hz = distanceSquared <= 16 * 16 ? 120.0 : distanceSquared <= 24 * 24 ? 90.0 : 60.0;
        // Distribute consecutive runtime IDs across the interval. Measuring
        // age alone would refresh the entire crowd on the same frame.
        const double phase = static_cast<uint32_t>(id * 2654435769u) / 4294967296.0;
        return std::floor(previous * hz + phase) == std::floor(now * hz + phase);
    }

    struct CrowdPose {
        uint64_t spawn = 0, flags = 0, extended = 0;
        uint32_t swing = 0, hurt = 0;
        float scale = 1;
        int cape = 0;
        std::string main, off;
        bool valid = false;

        // The previous sample is still marked valid on the frame armor is equipped.
        template <class Actor> bool CanCacheBody(const Actor& e) const {
            if (!valid)
                return false;
            for (const auto& item : e.armor)
                if (!item.empty() && item != "minecraft:air")
                    return false;
            return true;
        }

        template <class Actor> bool Matches(const Actor& e, int physics) const {
            return valid && spawn == e.spawnSerial && flags == e.flags && extended == e.flagsExtended &&
                   swing == e.swingSerial && hurt == e.hurtSerial && scale == e.scale && cape == physics &&
                   main == e.mainHand && off == e.offHand;
        }

        template <class Actor> void Capture(const Actor& e, int physics) {
            spawn = e.spawnSerial;
            flags = e.flags;
            extended = e.flagsExtended;
            swing = e.swingSerial;
            hurt = e.hurtSerial;
            scale = e.scale;
            cape = physics;
            main = e.mainHand;
            off = e.offHand;
            valid = true;
        }
    };
}
