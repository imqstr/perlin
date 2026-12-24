#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/renderer/gpu/pack/PackMipPolicy.hpp"
#include "client/systems/renderer/gpu/pack/StorageBarriers.hpp"
#include "client/systems/renderer/gpu/pack/TextureSet.hpp"
#include "client/systems/renderer/gpu/pack/PackFrameWork.hpp"
#include <unordered_map>
#include <cassert>
#include <array>
#include <cstdio>
int main() {
    using namespace perlin::gpu;
    using namespace conduit;
    static_assert(PackExternalDepthWrite(true, true, false));
    static_assert(!PackExternalDepthWrite(true, true, true));
    static_assert(!PackExternalDepthWrite(false, true, false));
    static_assert(PackBaseDepthCopy(api::d3d12, 1920, 1080, 1920, 1080));
    static_assert(PackBaseDepthCopy(api::vulkan, 127, 35, 254, 70));
    static_assert(!PackBaseDepthCopy(api::vulkan, 127, 35, 126, 70));
    static_assert(!PackBaseDepthCopy(api::d3d12, 1920, 1080, 1920, 1079));
    static_assert(!PackBaseDepthCopy(api::metal, 1920, 1080, 1920, 1080));
    struct Hand {
        bool shadowOnly, depthTest, depthWrite, glintBlend;
    };
    const std::vector<Hand> hands{{true, true, true, false},
                                  {false, true, true, true},
                                  {false, true, false, false},
                                  {false, true, true, false}};
    constexpr std::array<size_t, 4> indices{0, 1, 2, 3};
    assert(!PackHandWritesDepth(hands, {}));
    assert(!PackHandWritesDepth(hands, std::span(indices).first(3)));
    assert(PackHandWritesDepth(hands, indices));
    constexpr auto target = format_use::color_target;
    for (auto backend : {api::d3d12, api::vulkan}) {
        assert(PackImageTargetClear(backend, texture_dim::tex2d, target, true));
        assert(!PackImageTargetClear(backend, texture_dim::tex3d, target, true));
        assert(!PackImageTargetClear(backend, texture_dim::tex2d, target, false));
        assert(!PackImageTargetClear(backend, texture_dim::tex2d, format_use::sampled, true));
    }
    static_assert(!PackImageTargetClear(api::metal, texture_dim::tex2d, target, true));
    constexpr memory_budget budget{.device_budget = 1000, .device_usage = 200, .valid = true};
    static_assert(CanOverlapPackResize(budget, 100, 200));
    static_assert(CanOverlapPackResize(budget, 200, 100));
    static_assert(!CanOverlapPackResize(budget, 100, 400));
    static_assert(!CanOverlapPackResize(budget, 0, 200));
    static_assert(!CanOverlapPackResize({}, 100, 200));
    static_assert(!CanOverlapPackResize({.device_budget = 1, .device_usage = 2, .valid = true}, 100, 100));
    static_assert(NativePackBufferFill(api::vulkan, 1024));
    static_assert(!NativePackBufferFill(api::vulkan, 1025));
    static_assert(!NativePackBufferFill(api::vulkan, 0));
    static_assert(!NativePackBufferFill(api::d3d12, 1024));
    struct Commands {
        bool direct = false, legacy = false;
        bool available = true;
        bool generate_sampled_mips(texture_handle, state before) {
            assert(before == state::color_target);
            direct = true;
            return available;
        }
        bool generate_mips(texture_handle) {
            legacy = true;
            return true;
        }
    };
    struct OlderCommands {
        bool generate_mips(texture_handle) {
            return false;
        }
    };
    struct Device {
        api backend;
        state current = state::color_target;
        int transitions = 0;
        api Api() const {
            return backend;
        }
        state StateOf(texture_handle) const {
            return current;
        }
        void SetState(texture_handle, state value) {
            current = value;
        }
        void Transition(Commands&, texture_handle, state value) {
            ++transitions;
            current = value;
        }
        void Transition(OlderCommands&, texture_handle, state value) {
            ++transitions;
            current = value;
        }
    };
    for (auto backend : {api::vulkan, api::d3d12, api::metal, api::d3d11, api::webgpu}) {
        for (bool available : {false, true}) {
            Commands commands;
            commands.available = available;
            Device device{backend};
            assert(BuildSampledMips(device, commands, texture_handle{1}));
            const bool eligible = backend == api::vulkan || backend == api::d3d12;
            assert(commands.direct == eligible);
            assert(commands.legacy == !(eligible && available));
            assert(device.current == state::shader_read);
            assert(device.transitions == (commands.legacy ? 2 : 0));
        }
    }
    OlderCommands old;
    Device fallback{api::vulkan};
    assert(!BuildSampledMips(fallback, old, texture_handle{1}));
    assert(fallback.transitions == 1 && fallback.current == state::copy_dst);
    for (unsigned mask = 0; mask < 256; ++mask) {
        PackDepthUsage batch;
        bool tests = false, writes = false;
        for (unsigned i = 0; i < 4; ++i) {
            const unsigned mode = (mask >> (i * 2)) & 3;
            batch.add(mode & 1, mode & 2);
            tests |= (mode & 1) != 0;
            writes |= mode == 3;
        }
        assert(batch.canSample(true, false) == (tests && !writes));
        assert(!batch.canSample(false, false) && !batch.canSample(true, true));
    }
    struct Legacy {
        unsigned calls = 0;
        void uav_barrier(texture_handle t) {
            assert(t.value == ++calls);
        }
        void uav_barrier(buffer_handle b) {
            assert(b.value == ++calls);
        }
    } legacy;
    struct Batch {
        unsigned calls = 0;
        void uav_barriers(std::span<const texture_handle> images, std::span<const buffer_handle> buffers) {
            ++calls;
            assert(images.size() == 2 && buffers.size() == 1);
            assert(images[0].value == 1 && images[1].value == 2 && buffers[0].value == 3);
        }
    } batch;
    static_assert(!pack_detail::BatchImageWrites<decltype(legacy)>(api::vulkan));
    static_assert(!pack_detail::BatchImageWrites<command_list>(api::metal));
    {
        pack_detail::PendingImageWrites<2> pending;
        const texture_handle a{31}, b{32}, c{33};
        assert(!pending.consume(a));
        assert(pending.add(a) && pending.add(b) && pending.add(a));
        assert(!pending.add(c));
        assert(pending.consume(a) && !pending.consume(a));
        assert(pending.add(c) && pending.consume(b) && pending.consume(c));
        assert(pending.add(a));
        pending.clear();
        assert(!pending.consume(a));
    }
    const std::array textures{texture_handle{1}, texture_handle{2}};
    const std::array buffers{buffer_handle{3}};
    pack_detail::StorageBarriers(legacy, {}, {});
    pack_detail::StorageBarriers(batch, {}, {});
    assert(!legacy.calls && !batch.calls);
    pack_detail::StorageBarriers(legacy, textures, buffers);
    pack_detail::StorageBarriers(batch, textures, buffers);
    assert(legacy.calls == 3 && batch.calls == 1);
    const pack_detail::TextureSet<48> base{};
    for (size_t i = 0; i < base.texture.size(); ++i) {
        auto key = base;
        assert(key == base);
        key.texture[i] = texture_handle{0x01000001u};
        assert(key != base);
        key = base;
        key.sampler[i] = 1;
        assert(key != base);
        key = base;
        key.dim[i] = texture_dim::tex3d;
        assert(key != base);
    }
    using Set = pack_detail::TextureSet<48>;
    struct Hash {
        size_t operator()(const Set& key) const {
            return key.texture[0].value;
        }
    };
    std::unordered_map<Set, unsigned, Hash> groups;
    PackRecent<pack_detail::TextureSetRef<Set>, unsigned> recent;
    auto query = base;
    query.texture[0] = texture_handle{42};
    const auto stored = groups.emplace(query, 7).first;
    recent.insertAfterMiss({&stored->first}, stored->second);
    groups.rehash(1024);
    unsigned result = 0;
    assert(recent.get({&query}, result) && result == 7);
    query.dim[47] = texture_dim::tex3d;
    assert(!recent.get({&query}, result));
    groups.clear();
    recent.clear();
    assert(!recent.get({&query}, result));
    PackMipValidity mips;
    texture_handle a{1}, b{2}, recycled{0x01000001u};
    assert(!mips.valid(a));
    mips.generated(a);
    mips.generated(a);
    mips.generated(b);
    assert(mips.valid(a) && mips.valid(b) && !mips.valid(recycled));
    for (int i = 0; i < 100; ++i) {
        mips.beginFrame(false);
        assert(mips.valid(a) && mips.valid(b));
    }
    mips.written(a);
    assert(!mips.valid(a) && mips.valid(b));
    mips.generated(a);
    mips.generated(recycled);
    mips.written(b);
    assert(mips.valid(a) && mips.valid(recycled) && !mips.valid(b));
    mips.beginFrame(true);
    assert(!mips.valid(a) && !mips.valid(recycled));
    mips.generated({});
    assert(!mips.valid({}));
    assert(PackMipCount(1920, 1080, true, format_use::mip_blit) == 11);
    assert(PackMipCount(1920, 1080, true, format_use::sampled) == 0);
    assert(PackMipCount(1920, 1080, false, format_use::sampled) == 1);
    std::puts("mip reuse, writes, handle generations and resize reset passed");
}
