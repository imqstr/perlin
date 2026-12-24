#include "client/systems/renderer/gpu/device/GpuCore.hpp"
#include "client/systems/renderer/gpu/device/SubmissionPlanning.hpp"
#include "client/systems/renderer/gpu/transfer/AtlasMipCache.hpp"
#include <gtest/gtest.h>
#include <array>
#include <cstring>
#include <random>
#include <vector>

using namespace perlin::gpu;
using namespace conduit;
namespace {

    TEST(GpuSubmission, PlansCopies) {
        std::mt19937 rng(12345);
        bool dirtyOk = true, lookupOk = true;
        for (size_t trial = 0; trial < 10000; ++trial) {
            std::vector<uint32_t> from(rng() % 257), to(rng() % 257);
            for (auto& x : from)
                x = rng() % 4;
            for (auto& x : to)
                x = rng() % 4;
            auto copy = from;
            copy.resize(to.size(), 0);
            size_t last = 0;
            submission::DirtySpans(std::span<const uint32_t>(to), std::span<const uint32_t>(from), rng() % 17,
                                   [&](size_t first, size_t count) {
                                       dirtyOk &= first >= last && count && first + count <= to.size();
                                       std::copy_n(to.begin() + first, count, copy.begin() + first);
                                       last = first + count;
                                   });
            dirtyOk &= copy == to;
            struct Batch {
                uint64_t begin, end;
            };
            std::vector<Batch> batches;
            uint64_t end = 0;
            for (unsigned i = 0; i < 20; ++i) {
                const uint64_t begin = end + rng() % 17;
                end = begin + 1 + rng() % 91;
                batches.push_back({begin, end});
            }
            for (unsigned i = 0; i < 32; ++i) {
                const uint64_t at = rng() % (end + 5);
                size_t ref = batches.size();
                for (size_t b = 0; b < batches.size(); ++b)
                    if (at >= batches[b].begin && at < batches[b].end)
                        ref = b;
                lookupOk &= ref == submission::FindStagingBatch(std::span<const Batch>(batches), at);
            }
        }
        SCOPED_TRACE("10000 randomized bounded copy recording partitions preserve every group exactly once");

        for (size_t trial = 0; trial < 10000; ++trial) {
            struct Group {
                size_t first, end;
            };
            std::vector<Group> groups;
            size_t end = 0;
            const size_t n = rng() % 128;
            for (size_t i = 0; i < n; ++i) {
                const size_t next = end + 1 + rng() % 50;
                groups.push_back({end, next});
                end = next;
            }
            std::array<submission::WorkRange, 4> jobs{};
            const size_t count = submission::PartitionGroups(std::span<const Group>(groups), jobs);
            size_t cursor = 0;
            EXPECT_EQ(count, std::min(n, jobs.size()));
            for (size_t i = 0; i < count; ++i) {
                EXPECT_EQ(jobs[i].first, cursor);
                EXPECT_GT(jobs[i].end, cursor);
                EXPECT_LE(jobs[i].end, n);
                cursor = jobs[i].end;
            }
            EXPECT_EQ(cursor, n);
        }

        EXPECT_TRUE(dirtyOk) << "10000 randomized cave visibility updates reconstruct the new mirror";
        EXPECT_TRUE(lookupOk) << "320000 staging batch lookups agree with linear reference";
        submission::CopyRange a{{1}, {2}, 8, 12, 4};
        EXPECT_TRUE(submission::MergeCopy(a, {{1}, {2}, 12, 16, 8}))
            << "contiguous source and destination ranges merge";
        EXPECT_EQ(a.bytes, 12);
        EXPECT_FALSE(submission::MergeCopy(a, {{1}, {2}, 8, 24, 8})) << "overlapping writes cannot merge";
        EXPECT_EQ(a.bytes, 12);
        EXPECT_FALSE(submission::MergeCopy(a, {{1}, {3}, 20, 24, 8}))
            << "different staging buffers cannot merge";
        EXPECT_EQ(submission::DrawBound(63, 128), 63)
            << "counted draw bound respects actual record count and hardware limit";
        EXPECT_TRUE(submission::CountFits(63, 128, 64));
        EXPECT_FALSE(submission::CountFits(65, 128, 64));
        EXPECT_FALSE(submission::CountFits(65, 64, 128));
        indexed_draw_range draw{{1}, 0, 3};
        EXPECT_TRUE(merge_indexed_draw_ranges(draw, {{1}, 60, 4}, 7))
            << "indirect merge preserves hardware limit";
        EXPECT_EQ(draw.count, 7);
        EXPECT_FALSE(merge_indexed_draw_ranges(draw, {{1}, 140, 1}, 7));
    }

    TEST(GpuSubmission, PlansTextureCopies) {
        struct R {
            uint32_t x, y, width, height;
        };
        std::mt19937 rng(83721);
        SCOPED_TRACE("12000 randomized exact rectangle-overlap checks plus 10000 touching disjoint strips");

        for (size_t trial = 0; trial < 12000; ++trial) {
            std::vector<R> rects;
            for (unsigned j = 0, n = rng() % 150; j < n; ++j) {
                if (trial & 1)
                    rects.push_back({0, j * 16, 100, 16});
                else
                    rects.push_back(
                        {static_cast<uint32_t>(rng() % 1000u), static_cast<uint32_t>(rng() % 1000u),
                         static_cast<uint32_t>(1 + rng() % 40u), static_cast<uint32_t>(1 + rng() % 40u)});
            }
            if ((trial & 3) == 1 && rects.size() > 2)
                rects.back().y = rects[1].y + 4;
            std::vector<const R*> sorted;
            for (const auto& r : rects)
                sorted.push_back(&r);
            std::sort(sorted.begin(), sorted.end(), [](auto a, auto b) {
                return a->x < b->x;
            });
            bool reference = false;
            for (size_t i = 0; i < rects.size(); ++i)
                for (size_t j = i + 1; j < rects.size(); ++j) {
                    const auto& a = rects[i];
                    const auto& b = rects[j];
                    reference |= a.x < uint64_t{b.x} + b.width && b.x < uint64_t{a.x} + a.width &&
                                 a.y < uint64_t{b.y} + b.height && b.y < uint64_t{a.y} + a.height;
                }
            EXPECT_EQ(reference, submission::OverlappingRects(std::span<const R* const>(sorted)));
        }
        std::vector<R> vertical(10000);
        std::vector<const R*> sorted;
        for (size_t i = 0; i < vertical.size(); ++i) {
            vertical[i] = {0, static_cast<uint32_t>(i * 2), 4, 2};
            sorted.push_back(&vertical[i]);
        }
        EXPECT_FALSE(submission::OverlappingRects(std::span<const R* const>(sorted)));
        vertical.back().y--;
        EXPECT_TRUE(submission::OverlappingRects(std::span<const R* const>(sorted)));

        AnimatedMipCache cache(640, 3);
        unsigned builds = 0;
        const auto get = [&](uint64_t key, size_t size = 100) -> const TileMips& {
            return cache.Get(key, [&] {
                ++builds;
                return TileMips{std::vector<uint8_t>(size, static_cast<uint8_t>(key))};
            });
        };
        SCOPED_TRACE("byte-bounded mip cache, LRU, oversized fallback, trailing-byte hash and batch budget");
        EXPECT_EQ(get(1)[0][0], 1);
        EXPECT_EQ(get(2)[0][0], 2);
        EXPECT_EQ(get(3)[0][0], 3);
        EXPECT_EQ(get(1)[0][0], 1);
        EXPECT_EQ(builds, 3);
        EXPECT_EQ(get(4)[0][0], 4);
        EXPECT_EQ(cache.size(), 3);
        EXPECT_LE(cache.bytes(), 640);
        EXPECT_EQ(get(1)[0][0], 1);
        EXPECT_EQ(builds, 4);
        EXPECT_EQ(get(2)[0][0], 2);
        EXPECT_EQ(builds, 5);
        EXPECT_EQ(get(99, 2048)[0].size(), 2048);
        EXPECT_LE(cache.bytes(), 640);
        EXPECT_EQ(cache.size(), 3);
        cache.clear();
        EXPECT_FALSE(cache.size());
        EXPECT_FALSE(cache.bytes());
        std::array<uint8_t, 12> tile{};
        const auto h = TileMipKey(tile.data(), tile.size(), 3);
        tile.back() = 1;
        EXPECT_NE(TileMipKey(tile.data(), tile.size(), 3), h);
        EXPECT_EQ(MipBatchSize(256 * 256 * 4, 1024), 16);
        EXPECT_EQ(MipBatchSize(16 * 1024 * 1024, 8), 1);
    }

    void Transfers(bool async) {
        // Minimal valid shader pack (no shader code): exercises the real Gpu class on the null device.
        const std::array<uint8_t, 22> pack{0x43, 0x44, 0x53, 0x48, 1, 0, 0, 0, 6};
        Gpu gpu;
        GpuSettings s;
        s.api = api::none;
        s.offscreen = true;
        s.width = 16;
        s.height = 16;
        s.asyncFreshUploads = async;
        s.asyncLiveUploads = false;
        s.parallelUploads = async;
        s.asyncTerrainCompute = false;
        std::string error;
        EXPECT_TRUE(gpu.Init(s, pack, &error));
        EXPECT_EQ(gpu.Settings().asyncFreshUploads, async) << "requested upload path selected";
        constexpr size_t bytes = 512u << 10;
        const auto make = [&](bool fresh) {
            buffer_desc d;
            d.size = bytes;
            d.usage = buffer_usage::vertex | buffer_usage::copy_dst | buffer_usage::copy_src;
            d.memory = memory_class::gpu_only;
            auto b = gpu.Dev().create_buffer(d);
            if (fresh)
                gpu.MarkFreshBuffer(b);
            return b;
        };
        std::mt19937 rng(56789);
        std::vector<uint8_t> expected(bytes), other(bytes);
        for (auto& b : expected)
            b = static_cast<uint8_t>(rng());
        for (auto& b : other)
            b = static_cast<uint8_t>(rng());
        // Rotate the frame slots repeatedly; exercise fresh, overlapping, small and live writes.
        auto live = make(false);
        for (unsigned frame = 0; frame < 6; ++frame) {
            gpu.BeginFrame();
            auto a = make(true), overlap = make(true), smallValue = make(true);
            EXPECT_TRUE(a);
            EXPECT_TRUE(overlap);
            EXPECT_TRUE(smallValue);
            EXPECT_TRUE(live);
            constexpr size_t part = 16u << 10;
            for (size_t at = 0; at < bytes; at += part)
                gpu.WriteBuffer(a, state::vertex_buffer, at, expected.data() + at, part);
            gpu.WriteBuffer(overlap, state::vertex_buffer, 0, expected.data(), bytes);
            // An overlapping write must not be reordered by the copy-queue planner.
            gpu.WriteBuffer(overlap, state::vertex_buffer, 0, other.data(), part);
            gpu.WriteBuffer(live, state::vertex_buffer, 0, other.data(), bytes);
            gpu.WriteBuffer(smallValue, state::vertex_buffer, 0, expected.data(), part);
            const auto before = gpu.Dev().stats().submits;
            auto* list = gpu.Dev().acquire_command_list(queue_type::graphics);
            gpu.Flush(*list);
            const auto after = gpu.Dev().stats().submits;
            EXPECT_EQ(after - before, (async ? 2 : 0));
            // The small write may share the eligible transfer batch, but overlap/live stay serial.
            gpu.FlushRings();
            gpu.Dev().submit(queue_type::graphics, list);
            const std::array<Gpu::BufferSource, 4> sources{{{a, state::vertex_buffer, bytes},
                                                            {overlap, state::vertex_buffer, bytes},
                                                            {live, state::vertex_buffer, bytes},
                                                            {smallValue, state::vertex_buffer, part}}};
            const auto read = gpu.ReadBuffers(sources);
            auto wantOverlap = expected;
            std::copy_n(other.begin(), part, wantOverlap.begin());
            ASSERT_EQ(read.size(), 4);
            EXPECT_EQ(read[0], expected);
            EXPECT_EQ(read[1], wantOverlap);
            EXPECT_EQ(read[2], other);
            EXPECT_EQ(read[3], std::vector<uint8_t>(expected.begin(), expected.begin() + part));
            for (auto b : {a, overlap, smallValue}) {
                gpu.ForgetBuffer(b);
                gpu.Dev().destroy(b);
            }
            gpu.EndFrame();
        }
        // A skipped frame keeps pending staged writes valid across ring reuse.
        gpu.BeginFrame();
        gpu.WriteBuffer(live, state::vertex_buffer, 0, expected.data(), bytes);
        gpu.EndFrame();
        gpu.BeginFrame();
        const std::array<Gpu::BufferSource, 1> sources{{{live, state::vertex_buffer, bytes}}};
        const auto read = gpu.ReadBuffers(sources);
        EXPECT_EQ(read[0], expected);
        gpu.EndFrame();
        gpu.ForgetBuffer(live);
        gpu.Dev().destroy(live);
        // Conflicting transitions on the same texture must retain ordering.
        gpu.BeginFrame();
        texture_desc td;
        td.width = td.height = 4;
        td.format = format::rgba8_unorm;
        td.usage = texture_usage::color_target | texture_usage::sampled;
        auto t = gpu.Dev().create_texture(td);
        auto* list = gpu.Dev().acquire_command_list(queue_type::graphics);
        const std::array<Gpu::TextureTransition, 4> transitions{{{t, state::color_target},
                                                                 {t, state::color_target},
                                                                 {t, state::shader_read},
                                                                 {t, state::color_target}}};
        gpu.TransitionBatch(*list, transitions);
        EXPECT_EQ(gpu.StateOf(t), state::color_target);
        gpu.Dev().submit(queue_type::graphics, list);
        gpu.ForgetTexture(t);
        gpu.Dev().destroy(t);
        gpu.EndFrame();
        gpu.Shutdown();
    }
    void LiveTransfers(bool async, bool deferred = false) {
        const std::array<uint8_t, 22> pack{0x43, 0x44, 0x53, 0x48, 1, 0, 0, 0, 6};
        Gpu gpu;
        GpuSettings s;
        s.api = api::none;
        s.offscreen = true;
        s.width = 16;
        s.height = 16;
        s.asyncFreshUploads = false;
        s.asyncLiveUploads = async;
        s.asyncTerrainCompute = false;
        s.framesInFlight = 2;
        std::string error;
        EXPECT_TRUE(gpu.Init(s, pack, &error));
        EXPECT_EQ(gpu.Settings().asyncLiveUploads, async);
        constexpr size_t bytes = 512u << 10;
        constexpr uint32_t width = 512, height = 256;
        buffer_desc bd{};
        bd.size = bytes;
        bd.usage = buffer_usage::vertex | buffer_usage::copy_src | buffer_usage::copy_dst;
        bd.memory = memory_class::gpu_only;
        const auto live = gpu.Dev().create_buffer(bd), overlap = gpu.Dev().create_buffer(bd);
        texture_desc td{};
        td.width = width;
        td.height = height;
        td.format = format::rgba8_unorm;
        const auto tex = gpu.CreateSampled(td), overlapTex = gpu.CreateSampled(td);
        EXPECT_TRUE(live);
        EXPECT_TRUE(overlap);
        EXPECT_TRUE(tex);
        EXPECT_TRUE(overlapTex);
        std::vector<uint8_t> base(bytes), alternate(bytes), expected(bytes), expectedTex(bytes);
        std::mt19937 rng(23456);
        for (auto& v : base)
            v = static_cast<uint8_t>(rng());
        for (auto& v : alternate)
            v = static_cast<uint8_t>(rng());
        for (unsigned frame = 0; frame < 8; ++frame) {
            gpu.BeginFrame();
            const auto& first = frame % 2 ? alternate : base;
            const auto& second = frame % 2 ? base : alternate;
            gpu.WriteBuffer(live, state::vertex_buffer, 0, first.data(), bytes / 2);
            gpu.WriteBuffer(live, state::vertex_buffer, bytes / 2, second.data() + bytes / 2, bytes / 2);
            expected = first;
            std::copy(second.begin() + bytes / 2, second.end(), expected.begin() + bytes / 2);
            // Overlap: keep original write order, including writes separated by another resource.
            gpu.WriteBuffer(overlap, state::vertex_buffer, 0, first.data(), bytes);
            gpu.WriteBuffer(overlap, state::vertex_buffer, bytes / 4, second.data(), bytes / 4);
            auto expectOverlap = first;
            std::copy_n(second.begin(), bytes / 4, expectOverlap.begin() + bytes / 4);
            // Two disjoint subregions of a fresh/live sampled texture, deliberately reversed.
            gpu.WriteTexture(tex, 0, 0, height / 2, width, height / 2, second.data() + bytes / 2);
            gpu.WriteTexture(tex, 0, 0, 0, width, height / 2, first.data());
            expectedTex = expected;
            gpu.WriteTexture(overlapTex, 0, 0, 0, width, height, first.data());
            gpu.WriteTexture(overlapTex, 0, 0, height / 4, width, height / 4, second.data());
            auto expectOverlapTex = first;
            std::copy_n(second.begin(), bytes / 4, expectOverlapTex.begin() + bytes / 4);
            auto* list = gpu.Dev().acquire_command_list(queue_type::graphics);
            const uint64_t before = gpu.Dev().stats().submits;
            fence_op copyReady{};
            gpu.FlushAtFrameStart(*list, deferred ? &copyReady : nullptr);
            const auto delta = gpu.Dev().stats().submits - before;
            EXPECT_EQ(delta, (async ? (frame ? 3u : 2u) - unsigned(deferred) : 0u));
            EXPECT_EQ(bool(copyReady.fence), (async && deferred));
            EXPECT_FALSE(gpu.HasPendingWrites());
            gpu.FlushRings();
            gpu.SubmitFrameGraphics(*list, copyReady);
            const std::array<Gpu::BufferSource, 2> bs{
                {{live, state::vertex_buffer, bytes}, {overlap, state::vertex_buffer, bytes}}};
            const auto read = gpu.ReadBuffers(bs);
            const std::array<texture_handle, 2> ts{tex, overlapTex};
            const auto images = gpu.ReadTextures(ts);
            ASSERT_EQ(read.size(), 2);
            EXPECT_EQ(read[0], expected);
            EXPECT_EQ(read[1], expectOverlap);
            ASSERT_EQ(images.size(), 2);
            EXPECT_EQ(images[0], expectedTex);
            EXPECT_EQ(images[1], expectOverlapTex);
            gpu.EndFrame();
        }
        // A tiny batch should not pay for dedicated queue submits.
        gpu.BeginFrame();
        gpu.WriteBuffer(live, state::vertex_buffer, 0, base.data(), 16);
        auto* list = gpu.Dev().acquire_command_list(queue_type::graphics);
        const auto before = gpu.Dev().stats().submits;
        gpu.FlushAtFrameStart(*list);
        EXPECT_EQ(gpu.Dev().stats().submits, before);
        // A later flush must not initiate a new live-resource handoff.
        gpu.WriteBuffer(live, state::vertex_buffer, 0, alternate.data(), bytes);
        gpu.FlushAtFrameStart(*list);
        EXPECT_EQ(gpu.Dev().stats().submits, before);
        gpu.FlushRings();
        gpu.Dev().submit(queue_type::graphics, list);
        gpu.EndFrame();
        // Both transfer staging slots were used. Let them go idle and verify reclamation.
        const auto warmBytes = gpu.Dev().stats().buffer_bytes;
        for (unsigned i = 0; i < 244; ++i) {
            gpu.BeginFrame();
            gpu.EndFrame();
        }
        if (async)
            EXPECT_LE(gpu.Dev().stats().buffer_bytes + (4ull << 20), warmBytes);
        gpu.ForgetBuffer(live);
        gpu.Dev().destroy(live);
        gpu.ForgetBuffer(overlap);
        gpu.Dev().destroy(overlap);
        gpu.DestroyTexture(tex);
        gpu.DestroyTexture(overlapTex);
        gpu.Shutdown();
    }
    TEST(GpuSubmission, FragmentedTexturesStayOnTheCopyQueue) {
        const std::array<uint8_t, 22> pack{0x43, 0x44, 0x53, 0x48, 1, 0, 0, 0, 6};
        Gpu gpu;
        GpuSettings settings;
        settings.api = api::none;
        settings.offscreen = true;
        settings.width = 16;
        settings.height = 16;
        settings.asyncTerrainCompute = false;
        std::string error;
        EXPECT_TRUE(gpu.Init(settings, pack, &error));
        constexpr uint32_t width = 256, height = 512;
        texture_desc td{};
        td.width = width;
        td.height = height;
        td.format = format::rgba8_unorm;
        const auto tex = gpu.CreateSampled(td);
        EXPECT_TRUE(tex);
        EXPECT_TRUE(gpu.Settings().asyncLiveUploads);
        std::vector<uint8_t> expected(size_t{width} * height * 4);
        std::mt19937 rng(673);
        for (unsigned frame = 0; frame < 4; ++frame) {
            gpu.BeginFrame();
            for (auto& v : expected)
                v = static_cast<uint8_t>(rng());
            // Same X coordinate, 512 distinct rows. The old 8192 comparison
            // cutoff treated this non-overlapping batch as unsafe for async copy.
            for (uint32_t y = height; y-- > 0;)
                gpu.WriteTexture(tex, 0, 0, y, width, 1, expected.data() + size_t{y} * width * 4);
            auto* list = gpu.Dev().acquire_command_list(queue_type::graphics);
            const auto before = gpu.Dev().stats().submits;
            fence_op ready{};
            gpu.FlushAtFrameStart(*list, &ready);
            EXPECT_TRUE(bool(ready.fence));
            EXPECT_EQ(gpu.Dev().stats().submits - before, (frame ? 2u : 1u));
            gpu.FlushRings();
            gpu.SubmitFrameGraphics(*list, ready);
            const std::array textures{tex};
            const auto read = gpu.ReadTextures(textures);
            ASSERT_EQ(read.size(), 1);
            EXPECT_EQ(read[0], expected);
            gpu.EndFrame();
        }
        gpu.DestroyTexture(tex);
        EXPECT_TRUE(gpu.Dev().debug_report().empty());
        gpu.Shutdown();
    }
    TEST(GpuSubmission, FreshBuffersUploadInParallel) {
        const std::array<uint8_t, 22> pack{0x43, 0x44, 0x53, 0x48, 1, 0, 0, 0, 6};
        Gpu gpu;
        GpuSettings s;
        s.api = api::none;
        s.offscreen = true;
        s.width = 16;
        s.height = 16;
        s.asyncFreshUploads = true;
        s.asyncLiveUploads = false;
        s.parallelUploads = true;
        s.asyncTerrainCompute = false;
        s.framesInFlight = 2;
        std::string error;
        EXPECT_TRUE(gpu.Init(s, pack, &error));
        constexpr size_t n = 80, bytes = 4096;
        buffer_desc bd{};
        bd.size = bytes;
        bd.memory = memory_class::gpu_only;
        bd.usage = buffer_usage::vertex | buffer_usage::copy_dst | buffer_usage::copy_src;
        EXPECT_TRUE(gpu.Settings().parallelUploads);
        std::mt19937 rng(827);
        std::vector<std::vector<uint8_t>> expected(n, std::vector<uint8_t>(bytes));
        for (unsigned frame = 0; frame < 6; ++frame) {
            gpu.BeginFrame();
            std::vector<Gpu::BufferSource> sources;
            for (auto& payload : expected) {
                auto h = gpu.Dev().create_buffer(bd);
                gpu.MarkFreshBuffer(h);
                sources.push_back({h, state::vertex_buffer, bytes});
                for (auto& v : payload)
                    v = static_cast<uint8_t>(rng());
                // More than one copy per resource; each group must stay together.
                gpu.WriteBuffer(h, state::vertex_buffer, 0, payload.data(), bytes / 2);
                gpu.WriteBuffer(h, state::vertex_buffer, bytes / 2, payload.data() + bytes / 2, bytes / 2);
            }
            auto* list = gpu.Dev().acquire_command_list(queue_type::graphics);
            fence_op done{};
            const auto before = gpu.Dev().stats().submits;
            gpu.FlushAtFrameStart(*list, &done);
            EXPECT_TRUE(bool(done.fence));
            EXPECT_EQ(gpu.Dev().stats().submits - before, 1);
            gpu.FlushRings();
            gpu.SubmitFrameGraphics(*list, done);
            EXPECT_EQ(gpu.ReadBuffers(sources), expected);
            for (const auto& source : sources) {
                gpu.ForgetBuffer(source.buffer);
                gpu.Dev().destroy(source.buffer);
            }
            gpu.EndFrame();
        }
        EXPECT_TRUE(gpu.Dev().debug_report().empty());
        gpu.Shutdown();
    }
    void MixedTransfers(bool async) {
        const std::array<uint8_t, 22> pack{0x43, 0x44, 0x53, 0x48, 1, 0, 0, 0, 6};
        Gpu gpu;
        GpuSettings s;
        s.api = api::none;
        s.offscreen = true;
        s.width = 16;
        s.height = 16;
        s.asyncFreshUploads = false;
        s.asyncLiveUploads = async;
        s.asyncTerrainCompute = true;
        s.framesInFlight = 2;
        std::string error;
        EXPECT_TRUE(gpu.Init(s, pack, &error));
        constexpr uint32_t big = 1024, smallValue = 256;
        constexpr size_t liveBytes = 512u << 10;
        buffer_desc bd{};
        bd.size = 2ull << 20;
        bd.usage = buffer_usage::vertex | buffer_usage::copy_dst | buffer_usage::copy_src;
        bd.memory = memory_class::gpu_only;
        auto live = gpu.Dev().create_buffer(bd);
        texture_desc td{};
        td.width = 512;
        td.height = 256;
        td.format = format::rgba8_unorm;
        auto liveTex = gpu.CreateSampled(td);
        buffer_desc sd{};
        sd.size = 4;
        sd.memory = memory_class::gpu_only;
        sd.cross_queue = true;
        sd.usage = buffer_usage::storage | buffer_usage::copy_src | buffer_usage::copy_dst;
        auto storage = gpu.Dev().create_buffer(sd);
        ASSERT_TRUE(live);
        ASSERT_TRUE(liveTex);
        ASSERT_TRUE(storage);
        const std::array resources{storage};
        std::mt19937 rng(3227);
        fence_op previous{};
        for (unsigned frame = 0; frame < 8; ++frame) {
            gpu.BeginFrame();
            auto fresh = gpu.Dev().create_buffer(bd);
            gpu.MarkFreshBuffer(fresh);
            const uint32_t dim = frame % 2 ? big : smallValue;
            // Alternate large fresh textures and small mixed batches. A second
            // fresh buffer exercises mixed destination kinds and FIFO completion.
            texture_desc ft = td;
            ft.width = ft.height = dim;
            auto freshTex = gpu.CreateSampled(ft);
            const size_t freshBytes = frame % 2 ? 1u << 20 : 16u << 10;
            std::vector<uint8_t> l(liveBytes), f(freshBytes), t(size_t{dim} * dim * 4), lt(liveBytes);
            for (auto* v : {&l, &f, &t, &lt})
                for (auto& x : *v)
                    x = static_cast<uint8_t>(rng());
            gpu.WriteBuffer(live, state::vertex_buffer, 0, l.data(), l.size());
            gpu.WriteTexture(liveTex, 0, 0, 0, td.width, td.height, lt.data());
            gpu.WriteBuffer(fresh, state::vertex_buffer, 0, f.data(), f.size());
            gpu.WriteTexture(freshTex, 0, 0, 0, dim, dim, t.data());
            const uint32_t marker = 0x2468ace0u + frame;
            auto* compute = gpu.AcquireTerrainCompute(resources, 4096);
            EXPECT_EQ(bool(compute), bool(frame));
            if (compute) {
                compute->barrier(buffer_barrier{storage, state::copy_src, state::copy_dst});
                compute->fill_buffer(storage, 0, 4, marker);
                compute->barrier(buffer_barrier{storage, state::copy_dst, state::copy_src});
                const auto beforeCompute = gpu.Dev().stats().submits;
                EXPECT_TRUE(gpu.SubmitTerrainCompute(*compute));
                EXPECT_EQ(gpu.Dev().stats().submits - beforeCompute, (async ? 0u : 1u));
            }
            auto* list = gpu.Dev().acquire_command_list(queue_type::graphics);
            const auto before = gpu.Dev().stats().submits;
            fence_op ready{};
            gpu.FlushAtFrameStart(*list, &ready);
            // First frame already has a live buffer fallback, but textures and
            // explicitly fresh buffers use a single copy. After that, large
            // mixed batches use fresh copy + deferred compute + release + live copy.
            const uint64_t expected = !async ? 0u : frame == 0 ? 1u : frame % 2 ? 4u : 3u;
            EXPECT_EQ(gpu.Dev().stats().submits - before, expected);
            EXPECT_EQ(bool(ready.fence), async);
            if (async && previous.fence) {
                EXPECT_EQ(previous.fence, ready.fence);
                EXPECT_EQ(ready.value, previous.value + 1);
            }
            previous = ready;
            if (!frame) {
                list->barrier(buffer_barrier{storage, state::undefined, state::copy_dst});
                list->fill_buffer(storage, 0, 4, marker);
                list->barrier(buffer_barrier{storage, state::copy_dst, state::copy_src});
            }
            gpu.FlushRings();
            gpu.SubmitFrameGraphics(*list, ready);
            const std::array<Gpu::BufferSource, 3> bs{{{live, state::vertex_buffer, l.size()},
                                                       {fresh, state::vertex_buffer, f.size()},
                                                       {storage, state::copy_src, 4}}};
            auto read = gpu.ReadBuffers(bs);
            const std::array<texture_handle, 2> ts{liveTex, freshTex};
            auto tex = gpu.ReadTextures(ts);
            ASSERT_EQ(read.size(), 3);
            EXPECT_EQ(read[0], l);
            EXPECT_EQ(read[1], f);
            uint32_t got = 0;
            if (read.size() == 3 && read[2].size() == 4)
                std::memcpy(&got, read[2].data(), 4);
            EXPECT_EQ(got, marker);
            ASSERT_EQ(tex.size(), 2);
            EXPECT_EQ(tex[0], lt);
            EXPECT_EQ(tex[1], t);
            gpu.ForgetBuffer(fresh);
            gpu.Dev().destroy(fresh);
            gpu.DestroyTexture(freshTex);
            gpu.EndFrame();
        }
        gpu.ForgetBuffer(live);
        gpu.Dev().destroy(live);
        gpu.DestroyTexture(liveTex);
        gpu.ForgetBuffer(storage);
        gpu.Dev().destroy(storage);
        EXPECT_TRUE(gpu.Dev().debug_report().empty());
        gpu.Shutdown();
    }
    void ExtendedTransfers(bool async) {
        const std::array<uint8_t, 22> pack{0x43, 0x44, 0x53, 0x48, 1, 0, 0, 0, 6};
        Gpu gpu;
        GpuSettings s;
        s.api = api::none;
        s.offscreen = true;
        s.width = 16;
        s.height = 16;
        s.asyncFreshUploads = false;
        s.asyncLiveUploads = async;
        s.asyncTerrainCompute = true;
        s.framesInFlight = 2;
        std::string error;
        EXPECT_TRUE(gpu.Init(s, pack, &error));
        EXPECT_TRUE(gpu.Settings().asyncTerrainCompute);
        EXPECT_EQ(gpu.Settings().asyncLiveUploads, async);
        texture_desc bc{};
        bc.format = format::bc1_unorm;
        bc.width = bc.height = 1023;
        bc.mips = 2;
        texture_desc vol{};
        vol.format = format::rgba8_unorm;
        vol.dim = texture_dim::tex3d;
        vol.width = vol.height = 256;
        vol.depth_or_layers = 3;
        vol.mips = 2;
        const auto compressed = gpu.CreateSampled(bc), volume = gpu.CreateSampled(vol);
        constexpr uint64_t bcBytes = 512u << 10, volBytes = 256u << 10;
        constexpr uint64_t total = bcBytes + 3 * volBytes;
        buffer_desc rd{};
        rd.size = total;
        rd.usage = buffer_usage::copy_dst;
        rd.memory = memory_class::readback;
        auto rb = gpu.Dev().create_buffer(rd);
        buffer_desc bd{};
        bd.size = 16384;
        bd.usage = buffer_usage::storage | buffer_usage::copy_dst | buffer_usage::copy_src;
        bd.memory = memory_class::gpu_only;
        bd.cross_queue = true;
        auto storage = gpu.Dev().create_buffer(bd);
        ASSERT_TRUE(compressed);
        ASSERT_TRUE(volume);
        ASSERT_TRUE(rb);
        ASSERT_TRUE(storage);
        const std::array<buffer_handle, 1> resources{storage};
        std::vector<uint8_t> expected(total);
        std::mt19937 rng(707);
        for (unsigned frame = 0; frame < 6; ++frame) {
            gpu.BeginFrame();
            for (auto& v : expected)
                v = static_cast<uint8_t>(rng());
            gpu.WriteTexture(compressed, 0, 0, 0, bc.width, bc.height, expected.data());
            for (uint32_t z = 0; z < 3; ++z)
                gpu.WriteTexture(volume, z, 0, 0, vol.width, vol.height,
                                 expected.data() + bcBytes + z * volBytes);
            // Invalid compressed origins, mip/slice, and row pitch must not overwrite good data.
            gpu.WriteTexture(compressed, 0, 1, 0, 4, 4, expected.data());
            gpu.WriteTexture(volume, 1, 0, 0, 128, 128, expected.data(), 0, 1);
            gpu.WriteTexture(volume, 0, 0, 0, 256, 256, expected.data(), 1);
            EXPECT_EQ(gpu.AcquireTerrainCompute(resources, 1), nullptr);
            auto* compute = gpu.AcquireTerrainCompute(resources, 4096);
            EXPECT_EQ(bool(compute), bool(frame));
            const uint32_t value = 0x12345678u + frame;
            if (compute) {
                const auto preCompute = gpu.Dev().stats().submits;
                compute->barrier(buffer_barrier{storage, state::copy_src, state::copy_dst});
                compute->fill_buffer(storage, 0, bd.size, value);
                compute->barrier(buffer_barrier{storage, state::copy_dst, state::copy_src});
                EXPECT_TRUE(gpu.SubmitTerrainCompute(*compute));
                // The null backend advertises a shared native lane. Upload
                // scheduling should defer this compute submission only when
                // the dedicated copy path is actually enabled.
                EXPECT_EQ(gpu.Dev().stats().submits - preCompute, (async ? 0u : 1u));
                EXPECT_EQ(gpu.AcquireTerrainCompute(resources, 4096), nullptr);
            }
            auto* list = gpu.Dev().acquire_command_list(queue_type::graphics);
            const auto before = gpu.Dev().stats().submits;
            fence_op copyReady{};
            gpu.FlushAtFrameStart(*list, &copyReady);
            EXPECT_EQ(bool(copyReady.fence), async);
            EXPECT_EQ(gpu.Dev().stats().submits - before, (async ? (frame ? 3u : 1u) : 0u));
            if (!frame) {
                list->barrier(buffer_barrier{storage, state::undefined, state::copy_dst});
                list->fill_buffer(storage, 0, bd.size, value);
                list->barrier(buffer_barrier{storage, state::copy_dst, state::copy_src});
            }
            gpu.Transition(*list, compressed, state::copy_src);
            gpu.Transition(*list, volume, state::copy_src);
            buffer_texture_copy region{};
            region.width = bc.width;
            region.height = bc.height;
            region.buffer_row_pitch = 2048;
            list->copy_texture_to_buffer(rb, compressed, std::span(&region, 1));
            region.width = vol.width;
            region.height = vol.height;
            region.buffer_row_pitch = 1024;
            for (uint32_t z = 0; z < 3; ++z) {
                region.z = z;
                region.buffer_offset = bcBytes + z * volBytes;
                list->copy_texture_to_buffer(rb, volume, std::span(&region, 1));
            }
            gpu.Transition(*list, compressed, state::shader_read);
            gpu.Transition(*list, volume, state::shader_read);
            gpu.FlushRings();
            gpu.SubmitFrameGraphics(*list, copyReady);
            gpu.Dev().wait_idle();
            gpu.Dev().invalidate(rb, 0, total);
            const auto* data = gpu.Dev().map(rb);
            EXPECT_TRUE(data);
            EXPECT_TRUE(std::equal(expected.begin(), expected.end(), data));
            const std::array<Gpu::BufferSource, 1> bs{{{storage, state::copy_src, bd.size}}};
            const auto read = gpu.ReadBuffers(bs);
            ASSERT_EQ(read.size(), 1);
            EXPECT_EQ(read[0].size(), bd.size);
            if (read.size() == 1 && read[0].size() == bd.size)
                for (size_t at = 0; at < bd.size; at += 4) {
                    uint32_t got;
                    std::memcpy(&got, read[0].data() + at, 4);
                    EXPECT_EQ(got, value);
                }
            gpu.EndFrame();
        }
        // A pending update to a cull input must select the normal graphics path.
        gpu.BeginFrame();
        gpu.WriteBuffer(storage, state::copy_src, 0, expected.data(), bd.size);
        EXPECT_EQ(gpu.AcquireTerrainCompute(resources, 4096), nullptr);
        auto* list = gpu.Dev().acquire_command_list(queue_type::graphics);
        fence_op done{};
        gpu.FlushAtFrameStart(*list, &done);
        gpu.FlushRings();
        gpu.SubmitFrameGraphics(*list, done);
        gpu.EndFrame();
        gpu.Dev().wait_idle();
        gpu.DestroyTexture(compressed);
        gpu.DestroyTexture(volume);
        gpu.ForgetBuffer(storage);
        gpu.Dev().destroy(storage);
        gpu.Dev().destroy(rb);
        gpu.Shutdown();
    }
    TEST(GpuSubmission, LiveResourcesUploadInParallel) {
        const std::array<uint8_t, 22> pack{0x43, 0x44, 0x53, 0x48, 1, 0, 0, 0, 6};
        Gpu gpu;
        GpuSettings settings;
        settings.api = api::none;
        settings.offscreen = true;
        settings.width = 16;
        settings.height = 16;
        std::string error;
        EXPECT_TRUE(gpu.Init(settings, pack, &error));
        EXPECT_TRUE(gpu.Settings().asyncLiveUploads);
        EXPECT_TRUE(gpu.Settings().asyncFreshUploads);
        EXPECT_TRUE(gpu.Settings().parallelUploads);
        EXPECT_TRUE(gpu.Settings().asyncTerrainCompute);
        constexpr uint32_t n = 20, side = 128, bytes = side * side * 4;
        texture_desc td{};
        td.width = td.height = side;
        td.format = format::rgba8_unorm;
        buffer_desc bd{};
        bd.size = bytes;
        bd.memory = memory_class::gpu_only;
        bd.usage = buffer_usage::vertex | buffer_usage::copy_dst | buffer_usage::copy_src;
        std::vector<texture_handle> textures;
        std::vector<Gpu::BufferSource> buffers;
        for (uint32_t i = 0; i < n; ++i) {
            textures.push_back(gpu.CreateSampled(td));
            buffers.push_back({gpu.Dev().create_buffer(bd), state::vertex_buffer, bytes});
            EXPECT_TRUE(bool(textures.back()));
            EXPECT_TRUE(bool(buffers.back().buffer));
        }
        std::vector<std::vector<uint8_t>> expected(n, std::vector<uint8_t>(bytes));
        std::mt19937 rng(9201);
        for (unsigned frame = 0; frame < 6; ++frame) {
            gpu.BeginFrame();
            for (uint32_t i = 0; i < n; ++i) {
                auto& data = expected[i];
                for (auto& v : data)
                    v = static_cast<uint8_t>(rng());
                gpu.WriteTexture(textures[i], 0, 0, side / 2, side, side / 2, data.data() + bytes / 2);
                gpu.WriteTexture(textures[i], 0, 0, 0, side, side / 2, data.data());
                gpu.WriteBuffer(buffers[i].buffer, state::vertex_buffer, 0, data.data(), bytes / 2);
                gpu.WriteBuffer(buffers[i].buffer, state::vertex_buffer, bytes / 2, data.data() + bytes / 2,
                                bytes / 2);
            }
            auto* list = gpu.Dev().acquire_command_list(queue_type::graphics);
            fence_op done{};
            const auto before = gpu.Dev().stats().submits;
            gpu.FlushAtFrameStart(*list, &done);
            EXPECT_TRUE(bool(done.fence));
            EXPECT_FALSE(gpu.HasPendingWrites());
            EXPECT_EQ(gpu.Dev().stats().submits - before, (frame ? 2u : 1u));
            gpu.FlushRings();
            gpu.SubmitFrameGraphics(*list, done);
            EXPECT_EQ(gpu.ReadBuffers(buffers), expected);
            EXPECT_EQ(gpu.ReadTextures(textures), expected);
            gpu.EndFrame();
        }
        for (const auto& b : buffers) {
            gpu.ForgetBuffer(b.buffer);
            gpu.Dev().destroy(b.buffer);
        }
        for (auto t : textures)
            gpu.DestroyTexture(t);
        EXPECT_TRUE(gpu.Dev().debug_report().empty());
        gpu.Shutdown();
    }

    TEST(GpuSubmission, GraphicsPrefixIsIndependent) {
        const std::array<uint8_t, 22> pack{0x43, 0x44, 0x53, 0x48, 1, 0, 0, 0, 6};
        Gpu gpu;
        GpuSettings settings;
        settings.api = api::none;
        settings.offscreen = true;
        settings.width = 16;
        settings.height = 16;
        std::string error;
        EXPECT_TRUE(gpu.Init(settings, pack, &error));
        buffer_desc bd{};
        bd.size = 16384;
        bd.memory = memory_class::gpu_only;
        bd.usage = buffer_usage::storage | buffer_usage::copy_dst | buffer_usage::copy_src;
        bd.cross_queue = true;
        auto b = gpu.Dev().create_buffer(bd);
        const std::array resources{b};
        texture_desc td{};
        td.width = td.height = 16;
        td.format = format::d32_float;
        td.usage = texture_usage::depth_target;
        auto depth = gpu.Dev().create_texture(td);
        EXPECT_TRUE(depth);
        EXPECT_TRUE(b);
        const std::array transitions{Gpu::TextureTransition{depth, state::depth_write}};
        const std::array forced{Gpu::TextureTransition{depth, state::depth_write, true}};
        std::vector<texture_barrier> barriers;
        gpu.PlanTransitions(transitions, barriers);
        ASSERT_EQ(barriers.size(), 1);
        gpu.PlanTransitions(transitions, barriers);
        EXPECT_TRUE(barriers.empty());
        gpu.PlanTransitions(forced, barriers);
        ASSERT_EQ(barriers.size(), 1);
        EXPECT_EQ(barriers[0].before, state::depth_write);
        for (unsigned frame = 0; frame < 5; ++frame) {
            gpu.BeginFrame();
            const uint32_t value = 0xace01200u + frame;
            auto* compute = gpu.AcquireTerrainCompute(resources, 4096);
            EXPECT_EQ(bool(compute), bool(frame));
            if (compute) {
                compute->barrier(buffer_barrier{b, state::copy_src, state::copy_dst});
                compute->fill_buffer(b, 0, bd.size, value);
                compute->barrier(buffer_barrier{b, state::copy_dst, state::copy_src});
                EXPECT_TRUE(gpu.SubmitTerrainCompute(*compute));
            }
            auto* prefix = gpu.Dev().acquire_command_list(queue_type::graphics);
            fence_op done{};
            gpu.FlushAtFrameStart(*prefix, &done);
            auto ring1 = gpu.Ring(16, 4);
            ASSERT_TRUE(ring1.data);
            std::memset(ring1.data, 1, 16);
            const auto before = gpu.Dev().stats().submits;
            if (compute) {
                EXPECT_TRUE(gpu.SubmitIndependentGraphics(std::span<command_list* const>(&prefix, 1), done));
                prefix = gpu.Dev().acquire_command_list(queue_type::graphics);
                done = {};
            } else {
                prefix->barrier(buffer_barrier{b, state::undefined, state::copy_dst});
                prefix->fill_buffer(b, 0, bd.size, value);
                prefix->barrier(buffer_barrier{b, state::copy_dst, state::copy_src});
            }
            EXPECT_TRUE(gpu.SubmitTerrainReleaseGraphics(std::span<command_list* const>(&prefix, 1), done));
            auto ring2 = gpu.Ring(16, 4);
            EXPECT_TRUE(ring2.data);
            EXPECT_NE(ring2.buffer, ring1.buffer);
            if (ring2.data)
                std::memset(ring2.data, 2, 16);
            auto* tail = gpu.Dev().acquire_command_list(queue_type::graphics);
            gpu.FlushRings();
            gpu.SubmitFrameGraphics(*tail);
            EXPECT_EQ(gpu.Dev().stats().submits - before, (compute ? 3u : 2u));
            const std::array<Gpu::BufferSource, 1> sources{{{b, state::copy_src, bd.size}}};
            const auto got = gpu.ReadBuffers(sources);
            ASSERT_EQ(got.size(), 1);
            ASSERT_EQ(got[0].size(), bd.size);
            for (size_t at = 0; at < bd.size; at += 4) {
                uint32_t v;
                std::memcpy(&v, got[0].data() + at, 4);
                EXPECT_EQ(v, value);
            }
            gpu.EndFrame();
        }
        gpu.DestroyTexture(depth);
        gpu.ForgetBuffer(b);
        gpu.Dev().destroy(b);
        EXPECT_TRUE(gpu.Dev().debug_report().empty());
        gpu.Shutdown();
    }

    TEST(GpuSubmission, FreshWritesOnTheGraphicsQueue) {
        Transfers(false);
    }
    TEST(GpuSubmission, FreshWritesOnTheCopyQueue) {
        Transfers(true);
    }
    TEST(GpuSubmission, LiveWritesOnTheGraphicsQueue) {
        LiveTransfers(false);
    }
    TEST(GpuSubmission, LiveWritesAreHandedOver) {
        LiveTransfers(true);
    }
    TEST(GpuSubmission, DeferredAcquisitionSavesASubmission) {
        LiveTransfers(true, true);
    }
    TEST(GpuSubmission, CompressedAndVolumeWritesOnTheGraphicsQueue) {
        ExtendedTransfers(false);
    }
    TEST(GpuSubmission, CompressedAndVolumeWritesOnTheCopyQueue) {
        ExtendedTransfers(true);
    }
    TEST(GpuSubmission, MixedWritesOnTheGraphicsQueue) {
        MixedTransfers(false);
    }
    TEST(GpuSubmission, MixedWritesOnTheCopyQueue) {
        MixedTransfers(true);
    }
}
