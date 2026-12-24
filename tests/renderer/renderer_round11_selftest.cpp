#include "client/systems/gfx/GreedyRectangles.hpp"
#include "client/systems/renderer/chunk/DirtyMeshColumns.hpp"
#include "client/systems/renderer/chunk/MeshDemandView.hpp"
#include "client/systems/renderer/gpu/passes/PassFusionSearch.hpp"
#include "client/systems/renderer/gpu/device/RecentMaterialGroups.hpp"
#include "client/systems/renderer/gpu/passes/RecentSkinJobs.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <utility>
#include <vector>

namespace {
    using Clock = std::chrono::steady_clock;
    using Columns = std::vector<std::pair<int, int>>;

    struct FaceGrid {
        std::array<uint16_t, 16> rows{};
        std::array<int, 256> material{}, shade{};
        int stepX = 0, stepY = 0;
        bool Match(int a, int b, int dx, int dy) const {
            return material[a] == material[b] && shade[b] == shade[a] + dx * stepX + dy * stepY;
        }
    };

    std::vector<FaceGrid> Grids() {
        std::vector<FaceGrid> grids(20000);
        std::mt19937 rng(974931);
        for (size_t n = 0; n < grids.size(); ++n) {
            auto& g = grids[n];
            g.stepX = int(rng() % 5) - 2;
            g.stepY = int(rng() % 5) - 2;
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) {
                    const int cell = y * 16 + x;
                    const unsigned density = 35 + n % 65;
                    const bool filled =
                        n % 5 == 0 ? (x < 4 || y < 4 || (x > 7 && y > 5)) : rng() % 100 < density;
                    if (filled)
                        g.rows[y] |= uint16_t(1u << x);
                    g.material[cell] = n % 4 == 0 ? rng() % 4 : n % 4 == 1 ? x / 4 : 0;
                    g.shade[cell] = x * g.stepX + y * g.stepY + (n % 7 == 0 ? int(rng() % 3) : 0);
                }
            }
        }
        return grids;
    }

    void ValidatePlan(const FaceGrid& g, const perlin::mesh::RectanglePlan& plan) {
        auto pending = g.rows;
        for (unsigned i = 0; i < plan.count; ++i) {
            const auto rect = plan.rectangles[i];
            const int x = rect.cell % 16, y = rect.cell / 16;
            EXPECT_TRUE(rect.width);
            EXPECT_TRUE(rect.height);
            EXPECT_LE(x + rect.width, 16);
            EXPECT_LE(y + rect.height, 16);
            for (int dy = 0; dy < rect.height; ++dy) {
                for (int dx = 0; dx < rect.width; ++dx) {
                    const auto bit = uint16_t(1u << (x + dx));
                    EXPECT_TRUE(pending[y + dy] & bit);
                    EXPECT_TRUE(g.Match(rect.cell, (y + dy) * 16 + x + dx, dx, dy));
                    pending[y + dy] &= uint16_t(~bit);
                }
            }
        }
        EXPECT_TRUE(std::ranges::all_of(pending, [](uint16_t row) {
            return row == 0;
        }));
    }

    auto Plan(const FaceGrid& g, bool combine) {
        return perlin::mesh::GreedyRectangles(
            g.rows,
            [&](int a, int b, int dx, int dy) {
                return g.Match(a, b, dx, dy);
            },
            true, combine);
    }

    TEST(GreedyRectangles, RegionalPlansAreSmaller) {
        const auto grids = Grids();
        size_t improved = 0;
        for (const auto& g : grids) {
            const auto old = Plan(g, false), next = Plan(g, true);
            EXPECT_LE(next.count, old.count);
            ValidatePlan(g, next);
            improved += next.count < old.count;
        }
        EXPECT_GT(improved, 0);
    }

    void ReferenceColumns(const perlin::MeshDemandView& view, const Columns& dirty, Columns& out) {
        out.clear();
        for (const auto& [x, z] : dirty) {
            if (!view.NearBoundary(x, z))
                continue;
            perlin::VisitDirtyNeighbors(x, z, [&](int a, int b) {
                out.emplace_back(a, b);
            });
        }
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
    }

    void NewColumns(const perlin::MeshDemandView& view, const Columns& dirty, perlin::DirtyMeshColumns& grid,
                    Columns& out) {
        EXPECT_TRUE(grid.Reset(view.x, view.z, view.radius));
        for (const auto& [x, z] : dirty)
            if (view.NearBoundary(x, z))
                grid.AddNeighborhood(x, z);
        out.clear();
        grid.VisitColumns([&](int a, int b) {
            out.emplace_back(a, b);
        });
    }

    TEST(DirtyMeshColumns, MatchTheReference) {
        std::mt19937 rng(392741);
        perlin::DirtyMeshColumns grid;
        Columns dirty, expected, actual;
        for (int n = 0; n < 4000; ++n) {
            const int origin = n % 7 == 0   ? std::numeric_limits<int>::min()
                               : n % 7 == 1 ? std::numeric_limits<int>::max()
                                            : int(rng() % 100000) - 50000;
            const perlin::MeshDemandView view{origin, -300 + n, 1 + int(rng() % 128)};
            dirty.clear();
            const int extent = view.radius + 8;
            const size_t count = rng() % 700;
            for (size_t i = 0; i < count; ++i) {
                const int64_t x = int64_t(view.x) + int(rng() % (2 * extent)) - extent;
                const int z = view.z + int(rng() % (2 * extent)) - extent;
                dirty.emplace_back(static_cast<int>(std::clamp(x, int64_t(std::numeric_limits<int>::min()),
                                                               int64_t(std::numeric_limits<int>::max()))),
                                   z);
            }
            ReferenceColumns(view, dirty, expected);
            NewColumns(view, dirty, grid, actual);
            EXPECT_EQ(expected, actual);
        }
        EXPECT_FALSE(grid.Reset(0, 0, 0));
        EXPECT_FALSE(grid.Reset(0, 0, 129));
    }

    TEST(MaterialGroups, RecentOnesSurvive) {
        using Cache = perlin::gpu::RecentMaterialGroups<unsigned, unsigned, 4>;
        Cache cache;
        std::array<unsigned, 4> fifo{};
        size_t cursor = 0, oldHits = 0, hits = 0;
        // Three recurrent materials interleaved with one-off skins/tiles.
        for (unsigned i = 0; i < 10000; ++i) {
            for (unsigned key : {1u, 2u, 3u, 4u + i}) {
                if (std::ranges::find(fifo, key) != fifo.end())
                    ++oldHits;
                else {
                    fifo[cursor] = key;
                    cursor = (cursor + 1) % fifo.size();
                }
                const auto found = cache.Find(key);
                if (found) {
                    EXPECT_EQ(found, key + 1);
                    ++hits;
                } else
                    cache.Remember(key, key + 1);
            }
        }
        EXPECT_GT(hits, oldHits);
        cache.ForgetIf([](unsigned key) {
            return key == 2;
        });
        EXPECT_FALSE(cache.Find(2));
        EXPECT_EQ(cache.Find(1), 2);
        EXPECT_EQ(cache.Find(3), 4);
        cache.Remember(2, 19);
        EXPECT_EQ(cache.Find(2), 19);
        EXPECT_EQ(cache.Find(1), 2);
        cache.Clear();
        EXPECT_FALSE(cache.Find(1));
        EXPECT_FALSE(cache.Find(2));
    }

    TEST(SkinHistoryPoses, AreFoundAgain) {
        using namespace perlin::gpu;
        SkinPoseBytes poses, previous;
        std::array<uint8_t, 256> a{}, b{};
        a.fill(77);
        b.fill(22);
        size_t offset = poses.Append(a.data(), a.size());
        EXPECT_EQ(offset, 0);
        for (unsigned i = 0; i < 10000; ++i)
            EXPECT_EQ(poses.Append(a.data(), a.size()), offset);
        const size_t next = poses.Append(b.data(), b.size());
        EXPECT_EQ(next, a.size());
        EXPECT_TRUE(poses.Matches(offset, a.data(), a.size()));
        EXPECT_TRUE(poses.Matches(next, b.data(), b.size()));
        poses.Swap(previous);
        EXPECT_EQ(previous.Append(b.data(), b.size()), next);
        poses.Reset();
        EXPECT_EQ(poses.Append(b.data(), b.size()), 0);
        struct Params {
            uint32_t outBase, tint;
        };
        SkinResultHistory<Params> history;
        poses.Reset();
        history.BeginCommit();
        for (unsigned i = 0; i < 200; ++i)
            history.Remember(1 + i, {i * 256, i}, poses.Append(a.data(), a.size()), a.size());
        history.EndCommit(poses);
        for (unsigned repeat = 0; repeat < 500; ++repeat) {
            for (unsigned i = 0; i < 200; ++i) {
                const unsigned j = repeat & 1 ? 199 - i : i;
                EXPECT_TRUE(history.Matches(1 + j, {j * 256, j}, a.data(), a.size()));
                EXPECT_FALSE(history.Matches(1 + j, {j * 256 + 1, j}, a.data(), a.size()));
            }
        }
        history.Forget(101);
        EXPECT_FALSE(history.Matches(101, {100 * 256, 100}, a.data(), a.size()));
        EXPECT_TRUE(history.Matches(102, {101 * 256, 101}, a.data(), a.size()));
        history.Clear();
        EXPECT_FALSE(history.Matches(102, {101 * 256, 101}, a.data(), a.size()));
    }

    TEST(PassFusion, SkipsEmptyPasses) {
        enum Kind { EmptyCompatible, DrawCompatible, Blocked, WrongTarget };
        const auto skip = [](Kind kind) {
            return kind == EmptyCompatible;
        };
        const auto compatible = [](Kind kind) {
            return kind == DrawCompatible;
        };
        using perlin::gpu::FindFusionAfterEmpty;
        std::mt19937 rng(28271);
        for (unsigned n = 0; n < 10000; ++n) {
            std::array<Kind, 12> passes{};
            for (auto& kind : passes)
                kind = static_cast<Kind>(rng() % 4);
            const size_t start = rng() % passes.size();
            size_t expected = start;
            for (size_t i = start; i < passes.size(); ++i) {
                if (passes[i] == EmptyCompatible)
                    continue;
                if (passes[i] == DrawCompatible && i > start)
                    expected = i;
                break;
            }
            EXPECT_EQ(FindFusionAfterEmpty(std::span<const Kind>(passes), start, skip, compatible), expected);
        }
    }
}
