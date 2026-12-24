#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

namespace perlin::gpu {

    constexpr uint32_t kPackVertexBytes = 72;

    enum PackOffset : uint32_t {
        kPos = 0,
        kColor = 12,
        kUv = 16,
        kLight = 24,
        kNormal = 32,
        kEntity = 40,
        kMid = 48,
        kMidBlock = 56,
        kTangent = 64
    };

    // Terrain light coordinates are unsigned bytes. Binary16 represents
    // all of them exactly. The rest of the vertex is unchanged.
    constexpr uint32_t kCompactPackBytes = kPackVertexBytes - 4;
    constexpr uint32_t PackOffsetFor(uint32_t offset, bool compactLight) {
        return compactLight && offset > kLight ? offset - 4 : offset;
    }
    static_assert(PackOffsetFor(kTangent, true) + 8 == kCompactPackBytes);

    struct PackMesh {
        std::vector<uint8_t> bytes;
        uint32_t count = 0;

        void Vertex(float x, float y, float z, const uint8_t rgba[4], float u, float v);
        void Quad(const float centre[3], const float right[3], const float up[3], const uint8_t rgba[4],
                  float u0, float v0, float u1, float v1);
        bool Empty() const {
            return count == 0;
        }
        size_t SizeBytes() const {
            return bytes.size();
        }
    };

}
