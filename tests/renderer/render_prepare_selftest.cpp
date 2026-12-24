#include "client/systems/renderer/gpu/transfer/UniformStore.hpp"
#include "client/systems/renderer/gpu/passes/ViewProjectionCache.hpp"

#include <gtest/gtest.h>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace {
    struct Matrix {
        float m[4][4]{};
        static inline uint64_t products = 0;
        Matrix operator*(const Matrix& other) const {
            ++products;
            Matrix result;
            for (unsigned i = 0; i < 4; ++i)
                for (unsigned j = 0; j < 4; ++j)
                    for (unsigned k = 0; k < 4; ++k)
                        result.m[i][j] += m[i][k] * other.m[k][j];
            return result;
        }
    };
}

TEST(RenderPrepare, UniformRevisions) {
    std::mt19937 rng(20261209u);
    perlin::gpu::UniformStore store;
    constexpr size_t uniforms = 200, programs = 16;
    std::array<int, uniforms> ids{};
    std::array<std::string, uniforms> names;
    std::array<uint64_t, uniforms> revisions{};
    std::array<int32_t, uniforms> values{};
    for (size_t i = 0; i < uniforms; ++i) {
        names[i] = "uniform" + std::to_string(i);
        ids[i] = store.Id(names[i]);
    }
    std::array<conduit::program_info, programs> reflection{};
    std::array<std::vector<size_t>, programs> dependencies{};
    for (size_t i = 0; i < programs; ++i) {
        const size_t count = i ? i * 7 + 2 : 0;
        auto& p = reflection[i];
        p.uniform_bytes = static_cast<uint32_t>(std::max<size_t>(count, 1) * 4);
        for (size_t j = 0; j < count; ++j) {
            const size_t at = rng() % uniforms;
            dependencies[i].push_back(at);
            p.uniforms.push_back({names[at], static_cast<uint32_t>(j * 4), 4});
        }
        EXPECT_EQ(store.Revision(store.For(p, static_cast<int>(i))), 0);
    }
    // The original algorithm reduces every reflection entry's latest revision.
    // Compare that exact result for frequent, infrequent and recreated binders.
    for (unsigned step = 0; step < 200000; ++step) {
        const size_t index = rng() % uniforms;
        const int32_t next = step % 5 == 0 ? values[index] : static_cast<int32_t>(rng());
        const uint64_t previous = store.Version();
        if (step % 2)
            store.SetI(ids[index], &next, 1);
        else {
            const float bits = std::bit_cast<float>(next);
            store.Set(ids[index], &bits, 1);
        }
        if (next != values[index]) {
            EXPECT_EQ(store.Version(), previous + 1);
            values[index] = next;
            revisions[index] = store.Version();
        } else
            EXPECT_EQ(store.Version(), previous);
        if (step % 5003 == 0)
            store.ForgetBinders();
        const size_t program = step % 3 ? 15 : rng() % programs;
        const auto& p = reflection[program];
        const auto& binder = store.For(p, static_cast<int>(program));
        uint64_t expected = 0;
        for (size_t j : dependencies[program])
            expected = std::max(expected, revisions[j]);
        EXPECT_EQ(store.Revision(binder), expected);
        if (step % 127 == 0) {
            std::vector<uint8_t> bytes(p.uniform_bytes);
            store.Write(binder, bytes.data());
            for (size_t i = 0; i < dependencies[program].size(); ++i) {
                int32_t actual = 0;
                std::memcpy(&actual, bytes.data() + i * 4, 4);
                EXPECT_EQ(actual, values[dependencies[program][i]]);
            }
        }
    }
    // Hand-built binders (without a reflection index) use the full scan.
    perlin::gpu::UniformStore::Binder direct;
    direct.entries.push_back({ids[0], 0, 4});
    EXPECT_EQ(store.Revision(direct), revisions[0]);
    const int32_t replacement = values[0] ^ 1;
    store.SetI(ids[0], &replacement, 1);
    EXPECT_EQ(store.Revision(direct), store.Version());

    // Compare the entire slice, including gaps and overlapping reflected members.
    for (unsigned trial = 0; trial < 400; ++trial) {
        conduit::program_info layout{};
        layout.uniform_bytes = 256;
        std::array<uint8_t, 256> expected{}, actual;
        actual.fill(0xcd);
        for (unsigned j = 0; j < 16; ++j) {
            const size_t id = rng() % uniforms;
            const uint32_t size = trial % 2 ? 16 : 4 * (1 + rng() % 16);
            const uint32_t offset = trial % 2 ? 16 * j : 4 * (rng() % ((256 - size) / 4 + 1));
            layout.uniforms.push_back({names[id], offset, size});
            std::memcpy(expected.data() + offset, store.Get(ids[id]), size);
        }
        store.ForgetBinders();
        store.Write(store.For(layout, 0), actual.data());
        EXPECT_EQ(actual, expected);
    }
    // A wide ID range falls back to the full reduction without a large index.
    for (int i = 0; i < 1200; ++i)
        store.Id("extra" + std::to_string(i));
    conduit::program_info sparse{};
    sparse.uniform_bytes = 8;
    sparse.uniforms.push_back({names[0], 0, 4});
    sparse.uniforms.push_back({"extra1199", 4, 4});
    const auto& wide = store.For(sparse, 1);
    EXPECT_EQ(store.Revision(wide), store.Version());
    store.SetI("extra1199", 42);
    EXPECT_EQ(store.Revision(wide), store.Version());
}

TEST(RenderPrepare, LaterSlicesFollowEveryChange) {
    std::mt19937 rng(20261224u);
    for (const bool overlapping : {false, true}) {
        perlin::gpu::UniformStore store;
        conduit::program_info layout{};
        layout.uniform_bytes = 256;
        for (uint32_t i = 0; i < 12; ++i)
            layout.uniforms.push_back({"u" + std::to_string(i % 11), 20 * i, overlapping ? 32u : 16u});
        for (unsigned step = 0; step < 2000; ++step) {
            for (unsigned changes = rng() % 4; changes--;) {
                const std::array<int32_t, 8> value{static_cast<int32_t>(rng() % 3),
                                                   static_cast<int32_t>(rng())};
                store.SetI("u" + std::to_string(rng() % 14), value.data(), 1 + static_cast<int>(rng() % 8));
            }
            std::array<uint8_t, 256> expected{}, actual;
            for (const auto& m : layout.uniforms)
                std::memcpy(expected.data() + m.offset, store.Get(store.Id(m.name)), m.bytes);
            actual.fill(0xcd);
            store.Write(store.For(layout, 0), actual.data());
            ASSERT_EQ(actual, expected) << step;
        }
    }
}

TEST(RenderPrepare, ViewProjectionIsReused) {
    std::mt19937 rng(20261209u);

    Matrix p{}, v{};
    for (unsigned i = 0; i < 4; ++i)
        p.m[i][i] = v.m[i][i] = 1.0f;
    perlin::gpu::ViewProjectionCache<Matrix> cache;
    uint64_t recomputed = 0;
    for (unsigned step = 0; step < 100000; ++step) {
        if (step % 101 == 0)
            p.m[rng() % 4][rng() % 4] = static_cast<float>(int(rng() % 200) - 100) * 0.125f;
        if (step % 67 == 0)
            v.m[rng() % 4][rng() % 4] = static_cast<float>(int(rng() % 200) - 100) * 0.125f;
        if (step == 55)
            v.m[0][1] = -0.0f;
        const uint64_t before = Matrix::products;
        const Matrix& actual = cache.Get(p, v);
        recomputed += Matrix::products - before;
        const auto expected = p * v;
        EXPECT_EQ(std::memcmp(&actual, &expected, sizeof(Matrix)), 0);
    }
    EXPECT_LT(recomputed, 3000);
}
