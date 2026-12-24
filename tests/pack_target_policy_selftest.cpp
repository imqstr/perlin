#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/renderer/gpu/pack/PackTargetPolicy.hpp"
#include <cassert>
using conduit::format_use;
using perlin::gpu::ChoosePackTarget;
int main() {
    constexpr auto render = format_use::sampled | format_use::color_target | format_use::blendable;
    constexpr auto linear = render | format_use::sampled_linear;
    using perlin::gpu::ChooseExactPackTarget;
    constexpr auto noBlend = format_use::sampled | format_use::color_target;
    static_assert(ChooseExactPackTarget(noBlend, true, false).valid);
    static_assert(!ChooseExactPackTarget(noBlend, true, false).linear);
    static_assert(!ChooseExactPackTarget(noBlend, true, true).valid);
    static_assert(!ChooseExactPackTarget(format_use::none, true, false).valid);
    static_assert(!ChooseExactPackTarget(linear, true, true).fallback);
    auto a = ChoosePackTarget(linear, linear, true, true);
    assert(a.valid && !a.fallback && a.linear);
    a = ChoosePackTarget(format_use::none, linear, true, true);
    assert(a.valid && a.fallback && a.linear);
    a = ChoosePackTarget(render, linear, true, true);
    assert(a.valid && a.fallback && a.linear);
    a = ChoosePackTarget(render, linear, false, true);
    assert(a.valid && !a.fallback && !a.linear);
    a = ChoosePackTarget(render, render, true, true);
    assert(a.valid && !a.fallback && !a.linear);
    a = ChoosePackTarget(format_use::none, render, true, true);
    assert(a.valid && a.fallback && !a.linear);
    assert(!ChoosePackTarget(format_use::none, format_use::none, true, true).valid);
    a = ChoosePackTarget(render, linear, true, false);
    assert(a.valid && !a.fallback && a.linear);
    constexpr auto mipmapped = linear | format_use::mip_blit;
    a = ChoosePackTarget(linear, mipmapped, true, false, true);
    assert(a.valid && a.fallback && a.linear);
    a = ChoosePackTarget(mipmapped, mipmapped, true, false, true);
    assert(a.valid && !a.fallback && a.linear);
    assert(!ChoosePackTarget(linear, linear, true, false, true).valid);
}
