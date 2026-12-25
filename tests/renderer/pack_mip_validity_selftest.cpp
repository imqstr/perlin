
#include <gtest/gtest.h>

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
TEST(PackMipValidity, DepthWritesAndClears) {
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
    EXPECT_FALSE(PackHandWritesDepth(hands, {}));
    EXPECT_FALSE(PackHandWritesDepth(hands, std::span(indices).first(3)));
    EXPECT_TRUE(PackHandWritesDepth(hands, indices));
    constexpr auto target = format_use::color_target;
    for (auto backend : {api::d3d12, api::vulkan}) {
        EXPECT_TRUE(PackImageTargetClear(backend, texture_dim::tex2d, target, true));
        EXPECT_FALSE(PackImageTargetClear(backend, texture_dim::tex3d, target, true));
        EXPECT_FALSE(PackImageTargetClear(backend, texture_dim::tex2d, target, false));
        EXPECT_FALSE(PackImageTargetClear(backend, texture_dim::tex2d, format_use::sampled, true));
    }
    static_assert(!PackImageTargetClear(api::metal, texture_dim::tex2d, target, true));
}

TEST(PackMipValidity, ResizeBudget) {
    using namespace perlin::gpu;
    using namespace conduit;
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
    static_assert(NativePackBufferFill(api::metal, 1024));
}

TEST(PackMipValidity, ZeroCopiesCoverEverySliceOnce) {
    using namespace perlin::gpu;
    for (uint32_t depth : {1u, 2u, 15u, 16u, 17u, 96u, 192u, 511u, 512u}) {
        conduit::buffer_texture_copy image;
        image.buffer_row_pitch = 768;
        image.width = 192;
        image.height = 96;
        image.depth = depth;
        const uint64_t slice = uint64_t{image.buffer_row_pitch} * image.height;
        for (uint64_t spare : {uint64_t{0}, slice - 1, slice * depth}) {
            const uint64_t zeroBytes = slice * PackZeroShare(depth) + spare;
            std::array<conduit::buffer_texture_copy, kPackZeroCopies> copies;
            uint32_t next = 0;
            for (const auto& copy : PackZeroImageCopies(image, zeroBytes, copies)) {
                EXPECT_EQ(copy.z, next);
                EXPECT_EQ(copy.width, image.width);
                EXPECT_EQ(copy.height, image.height);
                EXPECT_LE(copy.buffer_offset + slice * copy.depth, zeroBytes);
                next += copy.depth;
            }
            EXPECT_EQ(next, depth);
        }
    }
}

TEST(PackMipValidity, SampledMips) {
    using namespace perlin::gpu;
    using namespace conduit;
    struct Commands {
        bool direct = false, legacy = false;
        bool available = true;
        bool generate_sampled_mips(texture_handle, state before) {
            EXPECT_EQ(before, state::color_target);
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
            EXPECT_TRUE(BuildSampledMips(device, commands, texture_handle{1}));
            const bool eligible = backend == api::vulkan || backend == api::d3d12;
            EXPECT_EQ(commands.direct, eligible);
            EXPECT_EQ(commands.legacy, !(eligible && available));
            EXPECT_EQ(device.current, state::shader_read);
            EXPECT_EQ(device.transitions, (commands.legacy ? 2 : 0));
        }
    }
    OlderCommands old;
    Device fallback{api::vulkan};
    EXPECT_FALSE(BuildSampledMips(fallback, old, texture_handle{1}));
    EXPECT_EQ(fallback.transitions, 1);
    EXPECT_EQ(fallback.current, state::copy_dst);
}

TEST(PackMipValidity, DepthUsage) {
    using namespace perlin::gpu;
    using namespace conduit;
    for (unsigned mask = 0; mask < 256; ++mask) {
        PackDepthUsage batch;
        bool tests = false, writes = false;
        for (unsigned i = 0; i < 4; ++i) {
            const unsigned mode = (mask >> (i * 2)) & 3;
            batch.add(mode & 1, mode & 2);
            tests |= (mode & 1) != 0;
            writes |= mode == 3;
        }
        EXPECT_EQ(batch.canSample(true, false), (tests && !writes));
        EXPECT_FALSE(batch.canSample(false, false));
        EXPECT_FALSE(batch.canSample(true, true));
    }
}

TEST(PackMipValidity, PendingWrites) {
    using namespace perlin::gpu;
    using namespace conduit;
    pack_detail::PendingImageWrites<2> pending;
    const texture_handle a{31}, b{32}, c{33};
    EXPECT_FALSE(pending.consume(a));
    EXPECT_TRUE(pending.add(a));
    EXPECT_TRUE(pending.add(b));
    EXPECT_TRUE(pending.add(a));
    EXPECT_FALSE(pending.add(c));
    EXPECT_TRUE(pending.consume(a));
    EXPECT_FALSE(pending.consume(a));
    EXPECT_TRUE(pending.add(c));
    EXPECT_TRUE(pending.consume(b));
    EXPECT_TRUE(pending.consume(c));
    EXPECT_TRUE(pending.add(a));
    pending.clear();
    EXPECT_FALSE(pending.consume(a));
}

TEST(PackMipValidity, BarriersAreBatched) {
    using namespace perlin::gpu;
    using namespace conduit;
    const std::array textures{texture_handle{1}, texture_handle{2}};
    const std::array buffers{buffer_handle{3}};
    struct Legacy {
        unsigned calls = 0;
        void uav_barrier(texture_handle t) {
            EXPECT_EQ(t.value, ++calls);
        }
        void uav_barrier(buffer_handle b) {
            EXPECT_EQ(b.value, ++calls);
        }
    } legacy;
    struct Batch {
        unsigned calls = 0;
        void uav_barriers(std::span<const texture_handle> images, std::span<const buffer_handle> buffers) {
            ++calls;
            ASSERT_EQ(images.size(), 2);
            ASSERT_EQ(buffers.size(), 1);
            EXPECT_EQ(images[0].value, 1);
            EXPECT_EQ(images[1].value, 2);
            EXPECT_EQ(buffers[0].value, 3);
        }
    } batch;
    static_assert(!pack_detail::BatchImageWrites<decltype(legacy)>(api::vulkan));
    static_assert(!pack_detail::BatchImageWrites<command_list>(api::metal));
    pack_detail::StorageBarriers(legacy, {}, {});
    pack_detail::StorageBarriers(batch, {}, {});
    EXPECT_FALSE(legacy.calls);
    EXPECT_FALSE(batch.calls);
    pack_detail::StorageBarriers(legacy, textures, buffers);
    pack_detail::StorageBarriers(batch, textures, buffers);
    EXPECT_EQ(legacy.calls, 3);
    EXPECT_EQ(batch.calls, 1);
}

TEST(PackMipValidity, TextureSets) {
    using namespace perlin::gpu;
    using namespace conduit;
    const pack_detail::TextureSet<48> base{};
    for (size_t i = 0; i < base.texture.size(); ++i) {
        auto key = base;
        EXPECT_EQ(key, base);
        key.texture[i] = texture_handle{0x01000001u};
        EXPECT_NE(key, base);
        key = base;
        key.sampler[i] = 1;
        EXPECT_NE(key, base);
        key = base;
        key.dim[i] = texture_dim::tex3d;
        EXPECT_NE(key, base);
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
    EXPECT_TRUE(recent.get({&query}, result));
    EXPECT_EQ(result, 7);
    query.dim[47] = texture_dim::tex3d;
    EXPECT_FALSE(recent.get({&query}, result));
    groups.clear();
    recent.clear();
    EXPECT_FALSE(recent.get({&query}, result));
}

TEST(PackMipValidity, MipValidity) {
    using namespace perlin::gpu;
    using namespace conduit;
    PackMipValidity mips;
    texture_handle a{1}, b{2}, recycled{0x01000001u};
    EXPECT_FALSE(mips.valid(a));
    mips.generated(a);
    mips.generated(a);
    mips.generated(b);
    EXPECT_TRUE(mips.valid(a));
    EXPECT_TRUE(mips.valid(b));
    EXPECT_FALSE(mips.valid(recycled));
    for (int i = 0; i < 100; ++i) {
        mips.beginFrame(false);
        EXPECT_TRUE(mips.valid(a));
        EXPECT_TRUE(mips.valid(b));
    }
    mips.written(a);
    EXPECT_FALSE(mips.valid(a));
    EXPECT_TRUE(mips.valid(b));
    mips.generated(a);
    mips.generated(recycled);
    mips.written(b);
    EXPECT_TRUE(mips.valid(a));
    EXPECT_TRUE(mips.valid(recycled));
    EXPECT_FALSE(mips.valid(b));
    mips.beginFrame(true);
    EXPECT_FALSE(mips.valid(a));
    EXPECT_FALSE(mips.valid(recycled));
    mips.generated({});
    EXPECT_FALSE(mips.valid({}));
    EXPECT_EQ(PackMipCount(1920, 1080, true, format_use::mip_blit), 11);
    EXPECT_EQ(PackMipCount(1920, 1080, true, format_use::sampled), 0);
    EXPECT_EQ(PackMipCount(1920, 1080, false, format_use::sampled), 1);
}
