#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/renderer/gpu/pack/PackVisibilityPolicy.hpp"
#include "client/systems/gfx/FrustumPlanes.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

int main() {
    using namespace perlin;
    using namespace perlin::gpu;
    struct Frustum {
        float planes[6][4]{};
    };
    struct Run {
        uint32_t page, first, count;
    };
    std::vector<Run> input{{1, 12, 6}, {0, 6, 6}, {1, 6, 6}}, prior, output;
    assert(UpdateShadowRuns(input, prior, output));
    assert(output.size() == 2 && output[1].first == 6 && output[1].count == 12);
    assert(!UpdateShadowRuns(input, prior, output));
    input[0].page = 2;
    assert(UpdateShadowRuns(input, prior, output) && output.size() == 3);
    input[0].count = 18;
    assert(UpdateShadowRuns(input, prior, output) && output.back().count == 18);
    input.clear();
    assert(UpdateShadowRuns(input, prior, output) && output.empty());
    Frustum f{};
    f.planes[0][0] = 1.0f;
    auto padded = PackTerrainFrustum(f, true);
    assert(!FrustumVisible(f.planes, -3, 0, 0, -1, 1, 1));
    assert(FrustumVisible(padded.planes, -3, 0, 0, -1, 1, 1));
    assert(!FrustumVisible(padded.planes, -4, 0, 0, -3, 1, 1));
    auto disabled = PackTerrainFrustum(f, false);
    assert(FrustumVisible(disabled.planes, -1000, 0, 0, -999, 1, 1));
    for (bool programmable : {false, true})
        for (bool requested : {false, true})
            for (bool valid : {false, true})
                assert(PackViewShadowCull(programmable, requested, valid) ==
                       (!programmable && requested && valid));
    PackShadowSelection s{};
    std::optional<PackShadowSelection> cache;
    assert(cache != s);
    cache = s;
    assert(cache == s);
    const auto changed = [&](auto update) {
        auto other = s;
        update(other);
        assert(cache != other);
    };
    changed([](auto& k) {
        ++k.epoch;
    });
    changed([](auto& k) {
        k.partial = true;
    });
    changed([](auto& k) {
        k.translucent = true;
    });
    changed([](auto& k) {
        k.programmable = true;
    });
    changed([](auto& k) {
        k.camZ = 0.001f;
    });
    changed([](auto& k) {
        k.lightPlanes[3][2] = 0.01;
    });
    changed([](auto& k) {
        k.viewPlanes[5][3] = 1;
    });
    changed([](auto& k) {
        k.shifts[2] = 1;
    });
    changed([](auto& k) {
        k.cacheSolid = true;
    });
    cache.reset();
    assert(cache != s);
    std::puts("pack visibility and shadow draw range caching policy passed");
}
