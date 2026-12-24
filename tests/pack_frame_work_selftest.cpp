#include "client/systems/renderer/gpu/pack/PackFrameWork.hpp"
#include <gtest/gtest.h>
#include <random>
#include <map>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace {
    using namespace perlin::gpu;
    TEST(PackFrameWork, DepthAndClearPolicy) {
        for (unsigned mask = 0; mask < 16; ++mask)
            EXPECT_EQ(PackDeferClear(mask & 1, mask & 2, mask & 4, mask & 8), (mask == 3));
        for (unsigned mask = 0; mask < 32; ++mask)
            EXPECT_EQ(PackShareShadowDepth(mask & 1, mask & 2, mask & 4, mask & 8, mask & 16),
                      (mask == 1 || mask == 25));
        for (unsigned mask = 0; mask < 16; ++mask)
            EXPECT_EQ(PackNeedsScreenDepth(mask & 1, mask & 2, mask & 4, mask & 8), (mask != 2));
        for (unsigned mask = 0; mask < 16; ++mask)
            EXPECT_EQ(PackShareDepth(mask & 1, mask & 2, mask & 4, mask & 8), (mask == 3));
        for (unsigned mask = 0; mask < 8; ++mask)
            EXPECT_EQ(PackAttachDepth(mask & 1, mask & 2, mask & 4), (mask != 2));
        static_assert(PackMayUseBuffers("layout(std430) readonly buffer Scene { int value; };"));
        static_assert(PackMayUseBuffers("buf##fer"));
        static_assert(PackMayUseBuffers("gbuffer buffer"));
        static_assert(!PackMayUseBuffers("buffer0 _buffer buffer_"));
        static_assert(PackMayUseBuffers("buf\\\nfer"));
        static_assert(!PackMayUseBuffers("uniform sampler2D gbufferTexture; float framebuffer;"));
    }

    TEST(PackFrameWork, TextureGroups) {
        std::array<int, 5> programs{};
        PackTextureTable<int, unsigned> table;
        for (unsigned pass = 0; pass < 5; ++pass) {
            table.clear();
            unsigned made = 0;
            for (unsigned repeat = 0; repeat < 3; ++repeat)
                for (unsigned skin = 2048; skin > 0; --skin)
                    for (unsigned program = 0; program < programs.size(); ++program) {
                        const auto id = pass * 100000 + skin * 5 + program;
                        EXPECT_EQ(table.get(&programs[program], uint64_t(skin) << 32,
                                            [&] {
                                                ++made;
                                                return id;
                                            }),
                                  id);
                    }
            EXPECT_EQ(made, programs.size() * 2048);
        }
    }

    TEST(PackFrameWork, AttachmentFlips) {
        static_assert(!PackNeedsClear(false, false));
        static_assert(PackNeedsClear(false, true));
        static_assert(PackNeedsClear(true, false));
        static_assert(PackNeedsClear(true, true));
        const std::array<int, 3> written{0, 2, 4};
        const std::map<int, bool> overrides{{0, false}, {1, true}, {4, true}, {-1, true}, {16, true}};
        std::array<bool, 16> alternates{};
        PlanPackAlternates(alternates, written, overrides);
        EXPECT_TRUE(alternates[0]);
        EXPECT_TRUE(alternates[1]);
        EXPECT_TRUE(alternates[2]);
        EXPECT_TRUE(alternates[4]);
        EXPECT_EQ(std::count(alternates.begin(), alternates.end(), true), 4);
        PlanPackAlternates(alternates, std::span<const int>{}, std::map<int, bool>{{7, true}, {9, false}});
        EXPECT_TRUE(alternates[7]);
        EXPECT_FALSE(alternates[9]);
        EXPECT_TRUE(alternates[0]);
        std::array<bool, 16> flippedBefore{};
        auto flip = PackFlipMask<16>(written, overrides, &flippedBefore);
        EXPECT_FALSE(flip[0]);
        EXPECT_TRUE(flip[1]);
        EXPECT_TRUE(flip[2]);
        EXPECT_FALSE(flip[3]);
        EXPECT_FALSE(flip[4]);
        EXPECT_EQ(std::count(flip.begin(), flip.end(), true), 2);
        EXPECT_FALSE(flippedBefore[0]);
        EXPECT_TRUE(flippedBefore[1]);
        EXPECT_TRUE(flippedBefore[2]);
        EXPECT_FALSE(flippedBefore[3]);
        EXPECT_TRUE(flippedBefore[4]);
        EXPECT_EQ(std::count(flippedBefore.begin(), flippedBefore.end(), true), 3);
    }

    TEST(PackFrameWork, SamplerSlots) {
        for (unsigned mask = 0; mask < 256; ++mask) {
            PackSamplerSlots<8> slots;
            for (unsigned slot = 0; slot < 8; ++slot)
                if (mask & (1u << slot)) {
                    slots.include(slot);
                    slots.include(slot);
                }
            unsigned seen = 0;
            slots.visit([&](size_t slot) {
                EXPECT_LT(slot, 8);
                EXPECT_FALSE(seen & (1u << slot));
                seen |= 1u << slot;
            });
            EXPECT_EQ((seen & mask), mask);
            EXPECT_EQ(std::popcount(seen & ~mask), (mask == 255 ? 0 : 1));
        }
        PackSamplerSlots<48> slots;
        slots.include(47);
        std::vector<size_t> visited;
        slots.visit([&](size_t slot) {
            visited.push_back(slot);
        });
        EXPECT_EQ(visited, (std::vector<size_t>{0, 47}));
    }

    TEST(PackFrameWork, RegisterWindow) {
        PackDrawRegisters window;
        PackUniformReuse<unsigned>::Scratch scratch;
        std::array<float, 1024> block{};
        window.include(176, 4);
        window.include(165, 1);
        window.include(177, 1);
        EXPECT_EQ(window.key(block, scratch).size(), 60);
        EXPECT_EQ(window.key(block, scratch).data(), block.data() + 660);
        PackUniformReuse<unsigned> uniforms;
        unsigned location = 0;
        uniforms.put(11, window.key(block, scratch), 13);
        block[660] = -0.f;
        EXPECT_FALSE(uniforms.get(11, window.key(block, scratch), location));
        block[660] = 0.f;
        EXPECT_TRUE(uniforms.get(11, window.key(block, scratch), location));
        EXPECT_EQ(location, 13);
        EXPECT_FALSE(uniforms.get(12, window.key(block, scratch), location));

        window.include(0, 2);
        window.include(254, 2);
        window.include(1, 2);
        const auto sparse = window.key(block, scratch);
        EXPECT_EQ(sparse.size(), 40);
        EXPECT_EQ(sparse.data(), scratch.data());
        uniforms.put(12, sparse, 42);
        block[500] = 5;
        EXPECT_TRUE(uniforms.get(12, window.key(block, scratch), location));
        EXPECT_EQ(location, 42);
        for (const auto index : {0, 11, 660, 663, 704, 719, 1016, 1023}) {
            block[index] = -0.0f;
            EXPECT_FALSE(uniforms.get(12, window.key(block, scratch), location));
            block[index] = 0.0f;
        }
        EXPECT_FALSE(uniforms.get(13, window.key(block, scratch), location));
        window.include(3, 162);
        EXPECT_TRUE(window.key(block, scratch).empty());
        window.include(0, 256);
        EXPECT_EQ(window.key(block, scratch).size(), block.size());
    }

    TEST(PackFrameWork, Buckets) {
        std::mt19937 rng(721);
        struct Draw {
            unsigned kind, count;
        };
        std::array<std::vector<std::size_t>, 17> buckets;
        for (int trial = 0; trial < 500; ++trial) {
            std::vector<Draw> draws;
            for (unsigned n = rng() % 1000; n--;)
                draws.push_back({unsigned(rng() % 17), unsigned(rng() % 5)});
            BucketPackDraws(draws, buckets);
            for (unsigned kind = 0; kind < buckets.size(); ++kind) {
                std::vector<std::size_t> expected;
                for (std::size_t i = 0; i < draws.size(); ++i)
                    if (draws[i].kind == kind && draws[i].count)
                        expected.push_back(i);
                EXPECT_EQ(expected, buckets[kind]);
            }
        }
    }

    TEST(PackFrameWork, ReadTransitions) {
        std::mt19937 rng(721);
        struct Transition {
            unsigned texture, to;
        };
        for (unsigned trial = 0; trial < 500; ++trial) {
            std::vector<Transition> reads, expected;
            for (unsigned j = 0; j < 64; ++j) {
                const unsigned tex = rng() % 12, state = rng() % 2;
                AppendPackRead(reads, tex, state);
                bool found = false;
                for (auto e : expected)
                    found |= e.texture == tex && e.to == state;
                if (!found)
                    expected.push_back({tex, state});
            }
            ASSERT_EQ(expected.size(), reads.size());
            for (unsigned i = 0; i < reads.size(); ++i) {
                EXPECT_EQ(reads[i].texture, expected[i].texture);
                EXPECT_EQ(reads[i].to, expected[i].to);
            }
        }
    }

    TEST(PackFrameWork, RecentEntries) {
        std::mt19937 rng(721);
        struct Key {
            unsigned value = 0;
            explicit Key() = default;
            explicit Key(unsigned v) : value(v) {}
            bool operator==(const Key&) const = default;
        };
        PackRecent<Key, unsigned> explicitKey;
        explicitKey.put(Key{42}, 7);
        unsigned explicitValue = 0;
        EXPECT_TRUE(explicitKey.get(Key{42}, explicitValue));
        EXPECT_EQ(explicitValue, 7);

        PackRecent<unsigned, unsigned> hot;
        for (unsigned i = 1; i <= 4; ++i)
            hot.put(i, i * 10);
        unsigned got = 0;
        EXPECT_TRUE(hot.get(1, got));
        EXPECT_EQ(got, 10);
        hot.put(5, 50);
        EXPECT_FALSE(hot.get(2, got)); // LRU eviction, not FIFO
        EXPECT_TRUE(hot.get(1, got));
        EXPECT_EQ(got, 10);
        hot.put(1, 100);
        EXPECT_TRUE(hot.get(1, got));
        EXPECT_EQ(got, 100);
        hot.clear();
        EXPECT_FALSE(hot.get(1, got));
        // Randomized cache correctness: hits must always equal the exact reference value.
        for (unsigned i = 0; i < 50000; ++i) {
            const unsigned k = rng() % 13;
            if (hot.get(k, got))
                EXPECT_EQ(got, k * 321);
            else
                hot.put(k, k * 321);
            if (i % 317 == 0)
                hot.clear();
        }
    }

    TEST(PackFrameWork, UniformReuse) {
        unsigned got = 0;
        PackUniformReuse<unsigned> reuse;
        std::array<float, 4> a{0.0f, 2.0f, 3.0f, 4.0f}, b{-0.0f, 2.0f, 3.0f, 4.0f};
        EXPECT_FALSE(reuse.get(1, a, got));
        reuse.put(1, a, 123);
        EXPECT_FALSE(reuse.get(1, b, got)); // signed zero has different bytes
        reuse.put(1, b, 456);
        EXPECT_TRUE(reuse.get(1, a, got));
        EXPECT_EQ(got, 123);
        EXPECT_TRUE(reuse.get(1, b, got));
        EXPECT_EQ(got, 456);
        EXPECT_FALSE(reuse.get(2, a, got)); // never retain previous frame ring offsets
        reuse.put(2, a, 789);
        EXPECT_TRUE(reuse.get(2, a, got));
        EXPECT_EQ(got, 789);
        reuse.clear();
        EXPECT_FALSE(reuse.get(2, a, got));
        std::array<float, 257> oversized{};
        reuse.put(2, oversized, 999);
        EXPECT_FALSE(reuse.get(2, oversized, got));

        // An uncacheable first request still crosses a frame boundary.
        reuse.put(2, a, 123);
        reuse.put(3, oversized, 999);
        EXPECT_FALSE(reuse.get(2, a, got));
        reuse.put(2, b, 456);
        EXPECT_FALSE(reuse.get(3, {}, got));
        EXPECT_FALSE(reuse.get(2, b, got));
    }

    TEST(PackFrameWork, PlaneSupport) {
        std::mt19937 rng(721);
        // Compare conservative plane support against an exhaustive corner test.
        std::uniform_real_distribution<float> dist(-100.f, 100.f);
        for (unsigned i = 0; i < 50000; ++i) {
            std::array<float, 3> lo{}, hi{};
            std::array<double, 4> plane{};
            for (auto& v : plane)
                v = dist(rng);
            for (int j = 0; j < 3; ++j) {
                lo[j] = dist(rng);
                hi[j] = lo[j] + std::abs(dist(rng));
            }
            double maxCorner = -std::numeric_limits<double>::infinity();
            for (unsigned corner = 0; corner < 8; ++corner) {
                double value = plane[3];
                for (int j = 0; j < 3; ++j)
                    value += plane[j] * ((corner & (1u << j)) ? hi[j] : lo[j]);
                maxCorner = std::max(maxCorner, value);
            }
            const bool culled = PackBoxOutside(plane, lo, hi);
            EXPECT_TRUE(!culled || maxCorner < 0.0);
            if (maxCorner < -1.0)
                EXPECT_TRUE(culled);
        }
        EXPECT_FALSE(PackBoxOutside({1, 0, 0, 0}, {-2, 0, 0}, {0, 1, 1}));
        EXPECT_FALSE(
            PackBoxOutside({std::numeric_limits<double>::quiet_NaN(), 0, 0, 0}, {-2, 0, 0}, {-1, 1, 1}));
    }
}
