#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/renderer/gpu/pack/PackFrameWork.hpp"
#include <cassert>
#include <cstdio>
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
    void CheckDepthAndClearPolicy() {
        for (unsigned mask = 0; mask < 16; ++mask)
            assert(PackDeferClear(mask & 1, mask & 2, mask & 4, mask & 8) == (mask == 3));
        for (unsigned mask = 0; mask < 32; ++mask)
            assert(PackShareShadowDepth(mask & 1, mask & 2, mask & 4, mask & 8, mask & 16) ==
                   (mask == 1 || mask == 25));
        for (unsigned mask = 0; mask < 16; ++mask)
            assert(PackNeedsScreenDepth(mask & 1, mask & 2, mask & 4, mask & 8) == (mask != 2));
        for (unsigned mask = 0; mask < 16; ++mask)
            assert(PackShareDepth(mask & 1, mask & 2, mask & 4, mask & 8) == (mask == 3));
        for (unsigned mask = 0; mask < 8; ++mask)
            assert(PackAttachDepth(mask & 1, mask & 2, mask & 4) == (mask != 2));
        static_assert(PackMayUseBuffers("layout(std430) readonly buffer Scene { int value; };"));
        static_assert(PackMayUseBuffers("buf##fer"));
        static_assert(PackMayUseBuffers("gbuffer buffer"));
        static_assert(!PackMayUseBuffers("buffer0 _buffer buffer_"));
        static_assert(PackMayUseBuffers("buf\\\nfer"));
        static_assert(!PackMayUseBuffers("uniform sampler2D gbufferTexture; float framebuffer;"));
    }

    void CheckTextureGroups() {
        std::array<int, 5> programs{};
        PackTextureTable<int, unsigned> table;
        for (unsigned pass = 0; pass < 5; ++pass) {
            table.clear();
            unsigned made = 0;
            for (unsigned repeat = 0; repeat < 3; ++repeat)
                for (unsigned skin = 2048; skin > 0; --skin)
                    for (unsigned program = 0; program < programs.size(); ++program) {
                        const auto id = pass * 100000 + skin * 5 + program;
                        assert(table.get(&programs[program], uint64_t(skin) << 32, [&] {
                            ++made;
                            return id;
                        }) == id);
                    }
            assert(made == programs.size() * 2048);
        }
    }

    void CheckAttachmentFlips() {
        static_assert(!PackNeedsClear(false, false));
        static_assert(PackNeedsClear(false, true));
        static_assert(PackNeedsClear(true, false));
        static_assert(PackNeedsClear(true, true));
        const std::array<int, 3> written{0, 2, 4};
        const std::map<int, bool> overrides{{0, false}, {1, true}, {4, true}, {-1, true}, {16, true}};
        std::array<bool, 16> alternates{};
        PlanPackAlternates(alternates, written, overrides);
        assert(alternates[0] && alternates[1] && alternates[2] && alternates[4]);
        assert(std::count(alternates.begin(), alternates.end(), true) == 4);
        PlanPackAlternates(alternates, std::span<const int>{}, std::map<int, bool>{{7, true}, {9, false}});
        assert(alternates[7] && !alternates[9] && alternates[0]);
        std::array<bool, 16> flippedBefore{};
        auto flip = PackFlipMask<16>(written, overrides, &flippedBefore);
        assert(!flip[0] && flip[1] && flip[2] && !flip[3] && !flip[4]);
        assert(std::count(flip.begin(), flip.end(), true) == 2);
        assert(!flippedBefore[0] && flippedBefore[1] && flippedBefore[2] && !flippedBefore[3] &&
               flippedBefore[4]);
        assert(std::count(flippedBefore.begin(), flippedBefore.end(), true) == 3);
    }

    void CheckSamplerSlots() {
        for (unsigned mask = 0; mask < 256; ++mask) {
            PackSamplerSlots<8> slots;
            for (unsigned slot = 0; slot < 8; ++slot)
                if (mask & (1u << slot)) {
                    slots.include(slot);
                    slots.include(slot);
                }
            unsigned seen = 0;
            slots.visit([&](size_t slot) {
                assert(slot < 8 && !(seen & (1u << slot)));
                seen |= 1u << slot;
            });
            assert((seen & mask) == mask);
            assert(std::popcount(seen & ~mask) == (mask == 255 ? 0 : 1));
        }
        PackSamplerSlots<48> slots;
        slots.include(47);
        std::vector<size_t> visited;
        slots.visit([&](size_t slot) {
            visited.push_back(slot);
        });
        assert((visited == std::vector<size_t>{0, 47}));
    }

    void CheckRegisterWindow() {
        PackDrawRegisters window;
        PackUniformReuse<unsigned>::Scratch scratch;
        std::array<float, 1024> block{};
        window.include(176, 4);
        window.include(165, 1);
        window.include(177, 1);
        assert(window.key(block, scratch).size() == 60 &&
               window.key(block, scratch).data() == block.data() + 660);
        PackUniformReuse<unsigned> uniforms;
        unsigned location = 0;
        uniforms.put(11, window.key(block, scratch), 13);
        block[660] = -0.f;
        assert(!uniforms.get(11, window.key(block, scratch), location));
        block[660] = 0.f;
        assert(uniforms.get(11, window.key(block, scratch), location) && location == 13);
        assert(!uniforms.get(12, window.key(block, scratch), location));

        window.include(0, 2);
        window.include(254, 2);
        window.include(1, 2);
        const auto sparse = window.key(block, scratch);
        assert(sparse.size() == 40 && sparse.data() == scratch.data());
        uniforms.put(12, sparse, 42);
        block[500] = 5;
        assert(uniforms.get(12, window.key(block, scratch), location) && location == 42);
        for (const auto index : {0, 11, 660, 663, 704, 719, 1016, 1023}) {
            block[index] = -0.0f;
            assert(!uniforms.get(12, window.key(block, scratch), location));
            block[index] = 0.0f;
        }
        assert(!uniforms.get(13, window.key(block, scratch), location));
        window.include(3, 162);
        assert(window.key(block, scratch).empty());
        window.include(0, 256);
        assert(window.key(block, scratch).size() == block.size());
    }

    void CheckBuckets(std::mt19937& rng) {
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
                assert(expected == buckets[kind]);
            }
        }
    }

    void CheckReadTransitions(std::mt19937& rng) {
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
            assert(expected.size() == reads.size());
            for (unsigned i = 0; i < reads.size(); ++i)
                assert(reads[i].texture == expected[i].texture && reads[i].to == expected[i].to);
        }
    }

    void CheckRecentEntries(std::mt19937& rng) {
        struct Key {
            unsigned value = 0;
            explicit Key() = default;
            explicit Key(unsigned v) : value(v) {}
            bool operator==(const Key&) const = default;
        };
        PackRecent<Key, unsigned> explicitKey;
        explicitKey.put(Key{42}, 7);
        unsigned explicitValue = 0;
        assert(explicitKey.get(Key{42}, explicitValue) && explicitValue == 7);

        PackRecent<unsigned, unsigned> hot;
        for (unsigned i = 1; i <= 4; ++i)
            hot.put(i, i * 10);
        unsigned got = 0;
        assert(hot.get(1, got) && got == 10);
        hot.put(5, 50);
        assert(!hot.get(2, got)); // LRU eviction, not FIFO
        assert(hot.get(1, got) && got == 10);
        hot.put(1, 100);
        assert(hot.get(1, got) && got == 100);
        hot.clear();
        assert(!hot.get(1, got));
        // Randomized cache correctness: hits must always equal the exact reference value.
        for (unsigned i = 0; i < 50000; ++i) {
            const unsigned k = rng() % 13;
            if (hot.get(k, got))
                assert(got == k * 321);
            else
                hot.put(k, k * 321);
            if (i % 317 == 0)
                hot.clear();
        }
    }

    void CheckUniformReuse() {
        unsigned got = 0;
        PackUniformReuse<unsigned> reuse;
        std::array<float, 4> a{0.0f, 2.0f, 3.0f, 4.0f}, b{-0.0f, 2.0f, 3.0f, 4.0f};
        assert(!reuse.get(1, a, got));
        reuse.put(1, a, 123);
        assert(!reuse.get(1, b, got)); // signed zero has different bytes
        reuse.put(1, b, 456);
        assert(reuse.get(1, a, got) && got == 123);
        assert(reuse.get(1, b, got) && got == 456);
        assert(!reuse.get(2, a, got)); // never retain previous frame ring offsets
        reuse.put(2, a, 789);
        assert(reuse.get(2, a, got) && got == 789);
        reuse.clear();
        assert(!reuse.get(2, a, got));
        std::array<float, 257> oversized{};
        reuse.put(2, oversized, 999);
        assert(!reuse.get(2, oversized, got));

        // An uncacheable first request still crosses a frame boundary.
        reuse.put(2, a, 123);
        reuse.put(3, oversized, 999);
        assert(!reuse.get(2, a, got));
        reuse.put(2, b, 456);
        assert(!reuse.get(3, {}, got));
        assert(!reuse.get(2, b, got));
    }

    void CheckPlaneSupport(std::mt19937& rng) {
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
            assert(!culled || maxCorner < 0.0);
            if (maxCorner < -1.0)
                assert(culled);
        }
        assert(!PackBoxOutside({1, 0, 0, 0}, {-2, 0, 0}, {0, 1, 1}));
        assert(!PackBoxOutside({std::numeric_limits<double>::quiet_NaN(), 0, 0, 0}, {-2, 0, 0}, {-1, 1, 1}));
    }
}

int main() {
    CheckDepthAndClearPolicy();
    CheckTextureGroups();
    CheckAttachmentFlips();
    CheckSamplerSlots();
    CheckRegisterWindow();
    std::mt19937 rng(721);
    CheckBuckets(rng);
    CheckReadTransitions(rng);
    CheckRecentEntries(rng);
    CheckUniformReuse();
    CheckPlaneSupport(rng);
    std::puts(
        "pack frame work selftest ok (500 randomized draw lists and 500 transition lists, 50000 cache lookups)");
}
