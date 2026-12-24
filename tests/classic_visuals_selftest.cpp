#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/actor/ClassicVisuals.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace perlin::entity::classic;
int main() {
    assert(TntScale(80) == 1 && TntScale(10) == 1);
    assert(std::abs(TntScale(5) - 1.01875f) < 1e-5f);
    assert(std::abs(TntScale(0) - 1.3f) < 1e-5f);
    assert(TntFlash(75) == 0 && TntFlash(80) > 0 && TntFlash(0) > TntFlash(80));
    assert(ArrowShake(0) == 0 && ArrowShake(-1) == 0 && std::abs(ArrowShake(7)) <= 7);
    const auto start = Eating(33), end = Eating(0);
    assert(start.ease == 0 && start.bob == 0 && end.ease == 1);
    assert(Eating(16).ease > .99f && Eating(32).ease == 0);
    std::puts("classic_visuals_selftest ok");
}
