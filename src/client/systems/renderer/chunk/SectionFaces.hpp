#pragma once

#include <cstdint>

namespace perlin::sectionvis {
    // The mesher packs unordered pairs of section faces in this order.
    enum Face : int { Down, Up, North, South, West, East };
    inline constexpr int kFaceCount = 6;
    inline constexpr int kPairCount = kFaceCount * (kFaceCount - 1) / 2;
    inline constexpr uint16_t kAllConnections = (1u << kPairCount) - 1;

    constexpr int FaceBit(Face face) {
        return 1 << face;
    }

    // Row a of the upper triangle starts after (5 + 4 + ... + (6 - a)) pairs.
    // Callers supply distinct faces in ascending order.
    constexpr int PairIndex(int a, int b) {
        return a * (2 * kFaceCount - 1 - a) / 2 + b - a - 1;
    }
}
