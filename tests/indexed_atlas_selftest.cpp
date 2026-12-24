#include "client/systems/renderer/gpu/device/GpuCore.hpp"
#include <gtest/gtest.h>
#include <random>
#include "util/ThreadPool.hpp"
#include <atomic>
using namespace conduit;
using namespace perlin::gpu;
TEST(IndexedAtlas, TextureKeys) {
    EXPECT_TRUE(GpuSettings{}.indexedAtlas);
    TextureSet key;
    for (size_t i = 0; i < kTextureSlots; ++i) {
        auto other = key;
        EXPECT_EQ(other, key);
        other.texture[i].value ^= 0x80000000u;
        EXPECT_NE(other, key);
        key = other;
        other.sampler[i] = SamplerKind::LinearMipClamp;
        EXPECT_NE(other, key);
        key = other;
    }
    auto indexedKey = key;
    indexedKey.indexedAtlas = true;
    EXPECT_NE(indexedKey, key);
}

TEST(IndexedAtlas, NeedsTheDeviceFeatures) {
    device_caps caps{};
    unsigned policies = 0;
    for (auto backend : {api::none, api::vulkan, api::d3d12, api::d3d11, api::metal, api::webgpu, api::gles})
        for (bool requested : {false, true})
            for (bool bindless : {false, true})
                for (bool nonuniform : {false, true})
                    for (uint32_t limit : {4u, 5u, 46u, 47u, 128u})
                        for (size_t count : {0u, 3u, 4u, 46u, 48u}) {
                            caps.features.bindless = bindless;
                            caps.features.nonuniform_sampled_textures = nonuniform;
                            caps.limits.max_sampled_textures_per_stage = limit;
                            const bool expected =
                                requested && (backend == api::vulkan || backend == api::d3d12) &&
                                (bindless || nonuniform) && limit >= 5 && count >= 4 && count + 1 <= limit;
                            EXPECT_EQ(IndexedAtlasSupported(backend, caps, count, requested), expected);
                            ++policies;
                        }
}

TEST(IndexedAtlas, TableMatchesTheReference) {
    auto instance = create_instance(api::none);
    auto dev = instance->create_device({});
    texture_desc td{};
    td.dim = texture_dim::tex2d_array;
    td.format = format::rgba8_unorm;
    td.depth_or_layers = 2;
    std::array<texture_handle, 16> textures{};
    for (auto& h : textures) {
        h = dev->create_texture(td);
        EXPECT_TRUE(h);
    }
    IndexedAtlasTable table;
    EXPECT_TRUE(table.Init(textures[0]));
    const bind_layout_entry entry{kAtlasTableBinding, binding_type::sampled_texture, shader_stage::fragment,
                                  kAtlasTableCount, texture_dim::tex2d_array};
    const auto layout = dev->create_bind_layout({std::span(&entry, 1)});
    EXPECT_TRUE(layout);
    std::mt19937 rng(20731);
    std::vector<bind_group_entry> snapshot, previous;
    std::array<texture_handle, 4> pages{};
    for (unsigned n = 0; n < 20000; ++n) {
        for (auto& page : pages)
            page = rng() % 4 ? textures[rng() % textures.size()] : texture_handle{};
        const auto old = previous;
        snapshot.clear();
        EXPECT_TRUE(table.Append(*dev, pages, snapshot));
        ASSERT_EQ(snapshot.size(), kAtlasTableCount);
        EXPECT_EQ(snapshot[0].texture.texture, textures[0]);
        for (uint32_t i = 0; i < pages.size(); ++i) {
            const auto& e = snapshot[i + 1];
            EXPECT_EQ(e.binding, kAtlasTableBinding);
            EXPECT_EQ(e.array_index, i + 1);
            EXPECT_EQ(e.texture.texture, (pages[i] ? pages[i] : textures[0]));
            EXPECT_EQ(e.texture.view_dim, texture_dim::tex2d_array);
        }
        for (size_t i = 0; i < old.size(); ++i)
            EXPECT_EQ(old[i].texture.texture, previous[i].texture.texture);
        if (n % 97 == 0) {
            auto group = dev->create_bind_group({layout, snapshot});
            EXPECT_TRUE(group);
            dev->destroy(group);
            dev->wait_idle();
        }
        previous = snapshot;
    }
    td.dim = texture_dim::tex2d;
    td.depth_or_layers = 1;
    const auto wrong = dev->create_texture(td);
    pages[0] = wrong;
    const auto count = snapshot.size();
    EXPECT_FALSE(table.Append(*dev, pages, snapshot));
    EXPECT_EQ(snapshot.size(), count);
    pages[0] = {};
    snapshot.clear();
    EXPECT_TRUE(table.Append(*dev, pages, snapshot));
    dev->destroy(wrong);
    for (auto h : textures)
        dev->destroy(h);
    dev->destroy(layout);
    dev->wait_idle();
    EXPECT_TRUE(dev->debug_report().empty());
}

TEST(IndexedAtlas, ParallelGrain) {
    for (size_t threads : {0u, 1u, 2u, 4u, 8u}) {
        perlin::ThreadPool pool(threads);
        for (size_t count : {0u, 1u, 63u, 64u, 255u, 257u, 1023u, 2048u, 10001u}) {
            std::vector<std::atomic<unsigned>> visited(count);
            pool.ParallelFor(count, [&](size_t i) {
                ++visited[i];
            });
            for (const auto& v : visited)
                EXPECT_EQ(v.load(), 1);
        }
    }
    EXPECT_EQ(perlin::ParallelWorkGrain(4096, 4), 16);
}
