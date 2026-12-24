#include "client/systems/renderer/gpu/terrain/TranslucentSort.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <numeric>

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x);                                             \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (0)
namespace {
    using namespace perlin::gpu;

    void CheckLinearFallback(float x, float z, size_t count) {
        TranslucentNeighborhood nearby;
        size_t visited = 0;
        nearby.ForEach(
            x, z, 1, count,
            [](int, int) -> size_t {
                std::abort();
            },
            [&](size_t index) {
                CHECK(index == visited);
                ++visited;
            });
        CHECK(visited == count);
    }

    void CheckNeighborhood() {
        CheckLinearFallback(0, 0, 2047);
        CheckLinearFallback(67108864.f, 0, 2048);
        CheckLinearFallback(0, -67108864.f, 2048);
        CheckLinearFallback(std::numeric_limits<float>::quiet_NaN(), 0, 2048);
        TranslucentNeighborhood nearby;
        std::vector<std::pair<int, int>> columns;
        for (int z = -32; z <= 32; ++z)
            for (int x = -32; x <= 32; ++x)
                columns.emplace_back(x, z);
        std::mt19937 order(42);
        for (uint64_t epoch = 0; epoch < 3; ++epoch) {
            std::shuffle(columns.begin(), columns.end(), order);
            std::array<size_t, 65 * 65> indices;
            for (size_t i = 0; i < columns.size(); ++i)
                indices[(columns[i].second + 32) * 65 + columns[i].first + 32] = i;
            size_t probes = 0;
            auto lookup = [&](int x, int z) {
                ++probes;
                return std::abs(x) <= 32 && std::abs(z) <= 32 ? indices[(z + 32) * 65 + x + 32] : SIZE_MAX;
            };
            for (int step = -600; step <= 600; ++step) {
                float x = static_cast<float>(step), z = -x * .5f;
                std::vector<size_t> expected, actual;
                auto inRange = [&](size_t i) {
                    const float dx = columns[i].first * 16.f + 8 - x;
                    const float dz = columns[i].second * 16.f + 8 - z;
                    return dx * dx + dz * dz <= 80.f * 80.f;
                };
                for (size_t i = 0; i < columns.size(); ++i)
                    if (inRange(i))
                        expected.push_back(i);
                nearby.ForEach(x, z, epoch, columns.size(), lookup, [&](size_t i) {
                    if (inRange(i))
                        actual.push_back(i);
                });
                CHECK(expected == actual);
            }
            CHECK(probes < 20000);
            size_t matches = 0, slot = 0;
            auto sparse = [&](int cx, int cz) {
                return cx == 0 && cz == 0 ? slot : SIZE_MAX;
            };
            for (size_t revision = 0; revision < 2; ++revision) {
                nearby.ForEach(0, 0, epoch + revision, columns.size(), sparse, [&](size_t i) {
                    CHECK(i == slot);
                    ++matches;
                });
                ++slot;
            }
            CHECK(matches == 2);
        }
    }

    void CheckUploadRanges() {
        for (size_t gapBytes : {4095u, 4096u}) {
            QuadUploadRanges ranges;
            ranges.Include({0, 1}, gapBytes);
            ranges.Include({2, 3}, gapBytes);
            CHECK(ranges.Spans().size() == (gapBytes == 4096 ? 2 : 1));
        }
        QuadUploadRanges split;
        split.Include({1, 3}, 400);
        split.Include({1000, 1002}, 400);
        CHECK(split.Spans().size() == 2);
        std::mt19937 scatter(507);
        for (int trial = 0; trial < 5000; ++trial) {
            QuadUploadRanges writes;
            std::array<bool, 1024> needed{};
            for (unsigned j = 0; j < 20; ++j) {
                uint32_t start = scatter() % 1000, end = start + 1 + scatter() % 24;
                writes.Include({start, end}, 400);
                std::fill(needed.begin() + start, needed.begin() + end, true);
            }
            CHECK(writes && writes.Spans().size() <= 4);
            uint32_t last = 0;
            for (auto range : writes.Spans()) {
                CHECK(range.first >= last && range.end <= needed.size());
                last = range.end;
                std::fill(needed.begin() + range.first, needed.begin() + range.end, false);
            }
            CHECK(std::ranges::find(needed, true) == needed.end());
        }
    }

    void CheckStableOrder(std::mt19937& rng) {
        std::vector<QuadSortKey> keys;
        for (int sample = 0; sample < 80; ++sample) {
            keys.resize(1024 + rng() % 12000);
            for (uint32_t i = 0; i < keys.size(); ++i)
                keys[i] = {sample % 2 ? float(rng() % 32) : float(rng()) / (1 + rng() % 1000), i};
            auto reference = keys;
            std::stable_sort(reference.begin(), reference.end(), [](auto a, auto b) {
                return a.first > b.first;
            });
            SortQuadKeys(keys);
            CHECK(keys == reference);
        }
    }

    void CheckStagedBytes(std::mt19937& rng) {
        std::vector<QuadSortKey> keys;
        std::vector<uint32_t> scratch;
        // Re-sort a section in place across frames, retaining stale GPU bytes
        // outside the upload intervals and checking both streams byte for byte.
        for (size_t bytes : {size_t(80), size_t(272), size_t(288)}) {
            constexpr uint32_t base = 17, count = 1024;
            std::vector<uint8_t> source((base + count) * bytes);
            for (auto& byte : source)
                byte = static_cast<uint8_t>(rng());
            auto expected = source, staged = source;
            std::vector<uint8_t> vertexScratch;
            std::vector<uint32_t> order(base + count);
            std::iota(order.begin(), order.end(), 0u);
            keys.resize(count);
            for (unsigned frame = 0; frame < 300; ++frame) {
                for (uint32_t i = 0; i < count; ++i)
                    keys[i] = {frame % 3 ? float(count - i) : float(rng() % 32), i};
                if (frame % 3) {
                    std::swap(keys[0].first, keys[1].first);
                    std::swap(keys[900].first, keys[901].first);
                }
                const auto span = SortQuadKeys(keys);
                PermuteQuadSpan(expected.data() + base * bytes, bytes, keys, span, vertexScratch);
                PermuteQuadSpan(order.data() + base, 1, keys, span, scratch);
                QuadUploadRanges writes;
                IncludeMovedQuads(writes, base, keys, span, bytes);
                if (frame % 3)
                    CHECK(writes.used == 2);
                for (const auto part : writes.Spans())
                    StageQuadOrder(staged.data() + part.first * bytes, source.data(), bytes,
                                   std::span<const uint32_t>(order).subspan(part.first, part.Count()));
                CHECK(staged == expected);
            }
        }
    }

    void CheckPermutations(std::mt19937& rng) {
        std::vector<QuadSortKey> keys;
        std::vector<uint32_t> scratch;
        uint64_t oldWords = 0, newWords = 0;
        for (uint32_t step = 0; step < 20000; ++step) {
            const uint32_t n = 4 + rng() % (step % 6 == 5 ? 1024 : 256);
            const uint32_t stride = 1 + rng() % 32;
            std::vector<uint32_t> original(n * stride);
            std::iota(original.begin(), original.end(), 1u);
            auto actual = original, simulatedGpu = original, expected = original;
            keys.resize(n);
            // Sorted keys, ties, nearby swaps, long moves and reverse order
            // cover both bounded insertion repair and the full-sort fallback.
            const uint32_t pattern = step % 8;
            for (uint32_t i = 0; i < n; ++i)
                keys[i] = {pattern == 0 ? float(rng() % 16) : float(n - i), i};
            if (pattern == 2 || pattern == 3 || pattern == 4) {
                constexpr std::array<uint32_t, 3> swapCounts{1, 8, 32};
                const uint32_t swaps = swapCounts[pattern - 2];
                for (uint32_t k = 0; k < swaps; ++k) {
                    const uint32_t i = rng() % (n - 1);
                    std::swap(keys[i].first, keys[i + 1].first);
                }
            } else if (pattern == 5) {
                std::swap(keys.front().first, keys.back().first);
            } else if (pattern == 6) {
                for (uint32_t i = 0; i < n; ++i)
                    keys[i].first = float(i);
            } else if (pattern == 7) {
                for (uint32_t i = 0; i < n; ++i)
                    keys[i].first = float((n - i) / 3);
            }
            auto reference = keys;
            std::sort(reference.begin(), reference.end(), [](const auto& a, const auto& b) {
                return a.first > b.first || (a.first == b.first && a.second < b.second);
            });
            bool moved = false;
            for (uint32_t i = 0; i < n; ++i) {
                std::copy_n(original.begin() + reference[i].second * stride, stride,
                            expected.begin() + i * stride);
                moved |= reference[i].second != i;
            }
            const auto span = SortQuadKeys(keys);
            CHECK(keys == reference);
            CHECK(bool(span) == moved);
            PermuteQuadSpan(actual.data(), stride, keys, span, scratch);
            CHECK(actual == expected);
            if (span) {
                CHECK(span.end <= n && reference[span.first].second != span.first &&
                      reference[span.end - 1].second != span.end - 1);
                std::copy_n(actual.begin() + span.first * stride, span.Count() * stride,
                            simulatedGpu.begin() + span.first * stride);
                oldWords += n * stride;
                newWords += span.Count() * stride;
            }
            CHECK(simulatedGpu == expected);
        }
        QuadSpan merged;
        merged.Include({4, 8});
        merged.Include({});
        merged.Include({20, 24});
        merged.Include({2, 5});
        CHECK(merged.first == 2 && merged.end == 24);
        CHECK(newWords < oldWords);
        std::printf("20000 exact permutation and upload comparisons; %llu -> %llu words\n",
                    static_cast<unsigned long long>(oldWords), static_cast<unsigned long long>(newWords));
    }
}

int main() {
    CheckNeighborhood();
    CheckUploadRanges();
    std::mt19937 rng(187245);
    CheckStableOrder(rng);
    CheckStagedBytes(rng);
    CheckPermutations(rng);
}
