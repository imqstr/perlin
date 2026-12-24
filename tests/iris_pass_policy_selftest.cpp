#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/javashaders/PassPolicy.hpp"
#include "client/systems/renderer/gpu/pack/PackAttachmentRouting.hpp"
#include "client/systems/renderer/gpu/pack/PackFrameWork.hpp"
#include <array>
#include <cassert>
#include <iostream>
#include <map>
#include <vector>

int main() {
    using namespace perlin::jshader;
    using namespace perlin::gpu;
    static_assert(EffectiveParticleOrder(ParticleOrder::Automatic, true) == ParticleOrder::After);
    static_assert(EffectiveParticleOrder(ParticleOrder::Automatic, false) == ParticleOrder::Mixed);
    static_assert(ParseParticleOrder("unknown") == ParticleOrder::Automatic);
    static_assert(EffectiveParticleOrder(ParticleOrder::Before, true) == ParticleOrder::Before);
    static_assert(EffectiveParticleOrder(ParticleOrder::After, false) == ParticleOrder::After);
    static_assert(EffectiveParticleOrder(ParticleOrder::Mixed, true) == ParticleOrder::Mixed);
    static_assert(ParticleBefore(ParseParticleOrder("before"), true));
    static_assert(ParticleBefore(ParseParticleOrder("mixed"), false));
    static_assert(!ParticleBefore(ParseParticleOrder("mixed"), true));
    static_assert(!ParticleBefore(ParseParticleOrder("after"), false));
    static_assert(PassBufferIndex("shadow", "shadowcolor0", 3) == 0);
    static_assert(PassBufferIndex("shadowed", "shadowcolor1", 3) == 3);
    static_assert(PassBufferIndex("shadowcomp12", "shadowcolor1", -1) == 1);
    static_assert(PassBufferIndex("shadow_solid", "shadowcolor", -1) == 0);
    static_assert(PassBufferIndex("shadowcomp", "colortex0", 0) == -1);
    static_assert(PassBufferIndex("composite", "colortex3", 3) == 3);
    static_assert(DrawPartitionIndependent("void main(){ gl_Position = ftransform(); }"));
    static_assert(!DrawPartitionIndependent("gl_PrimitiveID"));
    static_assert(!DrawPartitionIndependent("imageStore(x,p,c)"));
    static_assert(!DrawPartitionIndependent("gl_DrawIDARB"));
    static_assert(!DrawPartitionIndependent("gl_VertexID"));
    std::vector<int> targets;
    const std::array<int, 2> alternate{21, 22};
    const auto resolve = [&](int index) {
        return alternate[index];
    };
    assert(ResolvePackAttachments(std::vector<int>{1, 0}, 2, 2, resolve, targets));
    assert((targets == std::vector<int>{22, 21}));
    assert(!ResolvePackAttachments(std::vector<int>{2}, 2, 2, resolve, targets));
    assert(!ResolvePackAttachments(std::vector<int>{1, 1}, 2, 2, resolve, targets));
    assert(targets.empty());
    assert(!ResolvePackAttachments(std::vector<int>{0, -1}, 2, 2, resolve, targets));
    assert(targets.empty());
    assert(!ResolvePackAttachments(std::vector<int>{0, 1}, 2, 1, resolve, targets));
    assert(!ResolvePackAttachments(
        std::vector<int>{0, 1}, 2, 2,
        [](int) {
            return 42;
        },
        targets));
    assert(targets.empty());
    assert(!ResolvePackAttachments(
        std::vector<int>{0}, 2, 2,
        [](int) {
            return 0;
        },
        targets));
    const std::vector<int> written{0, 1};
    const auto mask = PackFlipMask<2>(written, std::map<int, bool>{{1, false}});
    assert(mask[0] && !mask[1]);
    std::cout << "Iris shadow target routing, flips, particle order and draw eligibility checks passed\n";
}
