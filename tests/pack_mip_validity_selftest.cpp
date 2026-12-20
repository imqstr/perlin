#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/renderer/gpu/PackMipPolicy.hpp"
#include <cassert>
#include <cstdio>
int main() {
    using namespace perlin::gpu;
    using namespace conduit;
    PackMipValidity mips;
    texture_handle a{1}, b{2}, recycled{0x01000001u};
    assert(!mips.valid(a));
    mips.generated(a); mips.generated(a); mips.generated(b);
    assert(mips.valid(a) && mips.valid(b) && !mips.valid(recycled));
    for (int i = 0; i < 100; ++i) {
        mips.beginFrame(false);
        assert(mips.valid(a) && mips.valid(b));
    }
    mips.written(a);
    assert(!mips.valid(a) && mips.valid(b));
    mips.generated(a); mips.generated(recycled);
    mips.written(b);
    assert(mips.valid(a) && mips.valid(recycled) && !mips.valid(b));
    mips.beginFrame(true);
    assert(!mips.valid(a) && !mips.valid(recycled));
    mips.generated({}); assert(!mips.valid({}));
    assert(PackMipCount(1920, 1080, true, format_use::mip_blit) == 11);
    assert(PackMipCount(1920, 1080, true, format_use::sampled) == 0);
    assert(PackMipCount(1920, 1080, false, format_use::sampled) == 1);
    std::puts("mip reuse, writes, handle generations and resize reset passed");
}
