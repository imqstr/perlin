#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/renderer/gpu/pack/PackTerrainColor.hpp"
#include <cassert>
#include <cstdio>
#include <random>
using perlin::gpu::PackTerrainColor;
int main() {
    // Original color 200/100/50, baked with directional shade .8 and AO .5.
    const uint32_t baked = 0xFF142850u;
    const uint32_t normal = 0xCC000000u;
    const float tangent = 1.0f + 0.5f / 16.0f;
    assert(PackTerrainColor(baked, normal, tangent, false, false) == 0xFF193264u);
    assert(PackTerrainColor(baked, normal, tangent, false, true) == 0x803264C8u);
    assert(PackTerrainColor(baked, normal, tangent, true, false) == baked);
    assert(PackTerrainColor(baked, normal, tangent, true, true) == 0x802850A0u);
    assert(PackTerrainColor(0xABCDEF12u, 0, 1.0625f, false, false) == 0xABCDEF12u);
    std::mt19937 rng(123);
    for (int i = 0; i < 100000; ++i) {
        unsigned tint = rng() % 256, shade = 128 + rng() % 128, ao = 8 + rng() % 9;
        const float a = float(ao) / 16.0f;
        const float sh = float(shade) / 255.0f;
        const auto bakedByte = static_cast<uint32_t>(float(tint) * sh * a + 0.5f);
        const uint32_t rgba = 0xFF000000u | bakedByte * 0x010101u;
        const auto result = PackTerrainColor(rgba, shade << 24, 2.0f + a / 16.0f, false, true);
        assert(std::abs(int(result & 255u) - int(tint)) <= 2);
        assert((result >> 24) == uint32_t(a * 255.0f + 0.5f));
    }
    std::puts("pack terrain shade/AO: 100000 quantization comparisons passed");
}
