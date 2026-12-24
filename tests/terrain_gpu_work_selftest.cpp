// Null-backend integration test. It validates real buffer uploads and the CPU
// scheduling/cache decisions; null does not execute shader instructions.
#include "client/systems/renderer/gpu/terrain/GpuTerrain.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainVertexPacking.hpp"
#include "client/systems/renderer/gpu/terrain/TerrainIndexPattern.hpp"
#include <gtest/gtest.h>
#include <cstring>
#include <set>
#include <utility>
using namespace perlin;
using namespace perlin::gpu;
namespace {
    void Put(std::vector<uint8_t>& v, uint32_t n, unsigned bytes) {
        for (unsigned i = 0; i < bytes; ++i)
            v.push_back(static_cast<uint8_t>(n >> (8 * i)));
    }
    std::vector<uint8_t> Pack() {
        std::vector<uint8_t> index;
        Put(index, 0, 2);
        Put(index, 2, 4);
        for (const char* name : {"terrain_cull", "hiz_build"}) {
            const auto n = std::strlen(name);
            Put(index, static_cast<uint32_t>(n), 2);
            index.insert(index.end(), name, name + n);
            Put(index, 0, 4);
            Put(index, 0, 2);
            Put(index, 1, 1);
            Put(index, 2, 1);
            Put(index, 1, 1);
            Put(index, 0, 1);
            Put(index, 0, 4);
            Put(index, 4, 4);
        }
        std::vector<uint8_t> p;
        Put(p, 0x48534443, 4);
        Put(p, 1, 4);
        Put(p, static_cast<uint32_t>(index.size()), 4);
        Put(p, 0, 4);
        p.insert(p.end(), index.begin(), index.end());
        Put(p, 0x07230203, 4);
        return p;
    }
    Tessellator Quad(bool exact, unsigned count = 1) {
        Tessellator t;
        t.Begin();
        t.EnterSection(0);
        constexpr float p[4][3] = {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}};
        constexpr float c[4][3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}};
        constexpr float lo = 1.f / 4096.f, hi = 31.f / 4096.f;
        const float end = exact ? hi : 0.0031234f;
        const float uv[4][2] = {{lo, lo}, {end, lo}, {end, end}, {lo, end}};
        for (unsigned i = 0; i < count; ++i)
            t.AddQuad(p, c, uv, false, 0.f, 15.f);
        t.End();
        return t;
    }
}
TEST(TerrainGpuWork, CompactPagesDrawEveryQuad) {
    Gpu g;
    GpuSettings s;
    s.api = conduit::api::none;
    s.width = s.height = 64;
    s.offscreen = true;
    s.terrainPageBytes = 16ull << 20;
    const auto pack = Pack();
    std::string error;
    ASSERT_TRUE(g.Init(s, pack, &error)) << error;
    ChunkMeshStore meshes;
    meshes.Init(g);
    meshes.SetVertexStride(kCompactVertexBytes);
    meshes.SetHalfUvPacking(true);
    GpuTerrain terrain;
    EXPECT_TRUE(terrain.Init(g, meshes));
    g.BeginFrame();
    auto a = Quad(true), b = Quad(false);
    EXPECT_TRUE(std::ranges::all_of(a.Vertices(), HalfUv));
    EXPECT_FALSE(std::ranges::all_of(b.Vertices(), HalfUv));
    meshes.Update(false, 0, 0, 16, a, 1);
    meshes.Update(false, 1, 0, 16, b, 1);
    EXPECT_EQ(meshes.Chunks(), 2);
    EXPECT_EQ(meshes.Pages(), 2);
    bool packed = false, full = false;
    for (const auto& [key, chunk] : meshes.ChunkMap()) {
        (void)key;
        const auto stride = meshes.VertexStride(chunk.page);
        packed |= stride == 24;
        full |= stride == 28;
        ASSERT_EQ(stride, (chunk.cx == 0 ? 24u : 28u));
    }
    EXPECT_TRUE(packed);
    EXPECT_TRUE(full);
    EXPECT_TRUE(meshes.PackedVertexBytes());
    // Real GPU staging and readback in the null backend, both vertex layouts.
    for (const auto& [key, chunk] : meshes.ChunkMap()) {
        (void)key;
        const auto stride = meshes.VertexStride(chunk.page);
        const auto& tess = chunk.cx == 0 ? a : b;
        const auto& idx = tess.Indices(RenderLayer::Solid);
        const unsigned order[4] = {idx[0], idx[1], idx[2], idx[5]};
        const uint64_t end = uint64_t{chunk.vOff + 4} * stride;
        const std::array<Gpu::BufferSource, 1> sources{
            {{meshes.Vertices(chunk.page), conduit::state::vertex_buffer, end}}};
        const auto read = g.ReadBuffers(sources);
        ASSERT_EQ(read.size(), 1);
        ASSERT_EQ(read[0].size(), end);
        std::array<uint8_t, 28> expected{};
        for (unsigned i = 0; i < 4; ++i) {
            const auto& vertex = tess.Vertices()[order[i]];
            if (stride == 20)
                PackValidatedHalfPosition(vertex, expected.data());
            else if (stride == 24)
                PackHalfUv(vertex, expected.data());
            else
                std::memcpy(expected.data(), &vertex, stride);
            ASSERT_FALSE(
                std::memcmp(read[0].data() + uint64_t{chunk.vOff + i} * stride, expected.data(), stride));
        }
    }

    const uint64_t epoch = meshes.MeshEpoch();
    meshes.Update(false, 0, 0, 16, a, 1);
    meshes.Remove(false, 100, 100);
    EXPECT_EQ(epoch, meshes.MeshEpoch());
    GpuTerrain::FrameInput in{};
    in.caveCulling = false;
    in.faceCull = false;
    for (auto& plane : in.frustum.planes)
        plane[3] = 1.f;
    const auto record = [&](bool reused) {
        if (!terrain.Prepare(in))
            return false;
        auto* list = g.Dev().acquire_command_list(conduit::queue_type::graphics);
        if (!list)
            return false;
        conduit::fence_op ready{};
        g.FlushAtFrameStart(*list, &ready);
        terrain.RecordEarly(*list);
        const bool ok = terrain.ReusedEarly() == reused;
        g.FlushRings();
        g.SubmitFrameGraphics(*list, ready);
        terrain.CommitFrame();
        return ok;
    };
    EXPECT_TRUE(record(false));
    EXPECT_EQ(terrain.Debug().commandCapacity, 4096);
    g.EndFrame();
    for (int i = 0; i < 4; ++i) {
        g.BeginFrame();
        ASSERT_TRUE(record(true));
        g.EndFrame();
    }
    g.BeginFrame();
    in.camera[0] = 1.f;
    EXPECT_TRUE(record(false));
    g.EndFrame();
    g.BeginFrame();
    meshes.Update(false, 0, 0, 16, a, 2);
    EXPECT_TRUE(record(false));
    g.EndFrame();
    g.BeginFrame();
    EXPECT_TRUE(record(true));
    g.EndFrame();
    g.BeginFrame();
    EXPECT_TRUE(terrain.LocalIndices());
    EXPECT_TRUE(meshes.LocalIndices());
    const uint64_t bytes = uint64_t{kLocalIndexCount} * sizeof(uint16_t);
    const std::array<Gpu::BufferSource, 1> sources{
        {{meshes.LocalIndices(), conduit::state::index_buffer, bytes}}};
    const auto read = g.ReadBuffers(sources);
    ASSERT_EQ(read.size(), 1);
    EXPECT_EQ(read[0].size(), bytes);
    constexpr unsigned corners[] = {0, 1, 2, 0, 2, 3};
    for (uint32_t q = 0; q < kLocalQuadCount; ++q)
        for (unsigned i = 0; i < 6; ++i) {
            uint16_t got = 0;
            std::memcpy(&got, read[0].data() + (q * 6 + i) * 2, 2);
            ASSERT_EQ(got, q * 4 + corners[i]);
        }
    const uint64_t oldPagePattern = (16ull << 20) / 24 / 4 * 6 * 4;
    constexpr uint64_t initialBudget = 2ull * 16384 * 6 * sizeof(uint32_t) + bytes;
    EXPECT_LE(meshes.IndexBytes(), initialBudget);
    EXPECT_LT(meshes.IndexBytes(), oldPagePattern);

    auto large = Quad(true, kLocalQuadCount + 19);
    meshes.Update(false, 2, 0, 16, large, 1);
    EXPECT_TRUE(record(false));
    const auto tally = terrain.RunReference(in, false);
    EXPECT_EQ(tally.indices, uint64_t{kLocalQuadCount + 21} * 6);
    EXPECT_EQ(tally.commands, 4);
    for (bool faces : {false, true}) {
        const auto full = terrain.RunReference(in, faces);
        const auto estimate = terrain.RunReference(in, faces, false);
        ASSERT_EQ(full.indices, estimate.indices);
        ASSERT_EQ(full.sections, estimate.sections);
        ASSERT_FALSE(estimate.commands);
    }
    g.EndFrame();
    g.BeginFrame();
    in.occlusion = true;
    in.depthWidth = 1920;
    in.depthHeight = 1080;
    EXPECT_TRUE(terrain.Prepare(in));
    EXPECT_TRUE(terrain.Occluding());
    conduit::texture_desc td{};
    td.width = in.depthWidth;
    td.height = in.depthHeight;
    td.format = conduit::format::d32_float;
    td.usage = conduit::texture_usage::depth_target | conduit::texture_usage::sampled;
    const auto depth = g.Dev().create_texture(td);
    EXPECT_TRUE(depth);
    const auto recordDepth = [&](conduit::texture_handle texture, uint32_t builds) {
        auto* cmd = g.Dev().acquire_command_list(conduit::queue_type::graphics);
        if (!cmd)
            return false;
        conduit::fence_op ready{};
        g.FlushAtFrameStart(*cmd, &ready);
        terrain.RecordEarly(*cmd);
        terrain.RecordLate(*cmd, texture);
        const bool valid =
            terrain.GetStats().hizDispatches == 3 && terrain.GetStats().hizGroupBuilds == builds;
        g.FlushRings();
        g.SubmitFrameGraphics(*cmd, ready);
        terrain.CommitFrame();
        g.EndFrame();
        return valid;
    };
    EXPECT_TRUE(recordDepth(depth, 1));
    g.BeginFrame();
    EXPECT_TRUE(terrain.Prepare(in));
    EXPECT_TRUE(recordDepth(depth, 0));
    g.Dev().wait_idle();
    g.ForgetTexture(depth);
    g.Dev().destroy(depth);
    g.BeginFrame();
    const auto replacement = g.Dev().create_texture(td);
    EXPECT_TRUE(replacement);
    EXPECT_TRUE(terrain.Prepare(in));
    EXPECT_TRUE(recordDepth(replacement, 1));
    g.Dev().wait_idle();
    g.ForgetTexture(replacement);
    g.Dev().destroy(replacement);

    g.BeginFrame();
    in.occlusion = false;
    in.depthWidth = in.depthHeight = 0;
    for (int i = 0; i < 520; ++i)
        meshes.Update(false, 10 + i % 32, 10 + i / 32, 16, a, 1);
    EXPECT_TRUE(record(false));
    EXPECT_TRUE(terrain.NearFirst());
    std::vector<GpuTerrain::Draw> draws;
    terrain.Draws(RenderLayer::Solid, false, draws);
    const auto d = terrain.Debug();
    constexpr auto layers = static_cast<uint32_t>(GpuTerrain::kLayers.size());
    const auto solid = static_cast<uint32_t>(GpuTerrain::LayerSlot(RenderLayer::Solid));
    using Stream = std::pair<bool, uint32_t>; // near stream, page
    std::set<Stream> expected, actual;
    std::set<uint32_t> pages;
    for (uint32_t i = 0; i < terrain.RecordCount(); ++i) {
        const auto& r = terrain.RecordData()[i];
        if (r.bucket >= d.bucketCount || r.bucket % layers != solid)
            continue;
        const auto page = r.bucket / layers;
        pages.insert(page);
        const float lo[] = {r.minX, r.minY, r.minZ}, hi[] = {r.maxX, r.maxY, r.maxZ};
        float distanceSquared = 0.0f;
        for (int axis = 0; axis < 3; ++axis) {
            const float delta = in.camera[axis] - std::clamp(in.camera[axis], lo[axis], hi[axis]);
            distanceSquared += delta * delta;
        }
        // The fixture uses records on both sides of the 40-block boundary.
        // Include the conservative margin so no potentially occupied stream is skipped.
        if (distanceSquared <= 1617.0f)
            expected.emplace(true, page);
        if (distanceSquared >= 1583.0f)
            expected.emplace(false, page);
    }
    bool sawFar = false, sawNear = false;
    for (const auto& draw : draws) {
        const uint32_t bucket = draw.page * layers + solid;
        ASSERT_LT(bucket, d.bucketCount);
        ASSERT_TRUE(draw.maxDraws);
        ASSERT_LE(draw.maxDraws, d.buckets[bucket * 2 + 1]);
        const bool nearStream = draw.countOffset >= uint64_t{3} * d.bucketCount * 4;
        const uint64_t count = (uint64_t{nearStream ? 3u * d.bucketCount : 0u} + bucket) * 4;
        const uint64_t command =
            (uint64_t{d.buckets[bucket * 2]} + (nearStream ? d.commandCapacity : 0u)) * 20;
        ASSERT_FALSE(nearStream && sawFar);
        ASSERT_EQ(draw.countOffset, count);
        ASSERT_EQ(draw.commandOffset, command);
        ASSERT_TRUE(actual.emplace(nearStream, draw.page).second);
        sawNear |= nearStream;
        sawFar |= !nearStream;
    }
    EXPECT_TRUE(sawNear) << "near-first streams: expected " << expected.size() << ", got " << actual.size()
                         << ", pages " << pages.size();
    EXPECT_TRUE(sawFar);
    EXPECT_EQ(actual, expected);
    EXPECT_LT(actual.size(), pages.size() * 2);
    EXPECT_EQ(terrain.RunReference(in, false).indices, uint64_t{kLocalQuadCount + 541} * 6);
    g.EndFrame();

    g.Dev().wait_idle();
    terrain.Shutdown();
    g.BeginFrame();
    meshes.SetHalfUvPacking(true, true);
    meshes.Update(false, 100, 100, 16, a, 1);
    bool sawHalfPosition = false;
    for (const auto& [key, chunk] : meshes.ChunkMap()) {
        (void)key;
        if (chunk.cx != 100 || chunk.cz != 100)
            continue;
        const auto stride = meshes.VertexStride(chunk.page);
        ASSERT_EQ(stride, 20);
        const uint64_t end = uint64_t{chunk.vOff + 4} * stride;
        const std::array<Gpu::BufferSource, 1> sources{
            {{meshes.Vertices(chunk.page), conduit::state::vertex_buffer, end}}};
        const auto read = g.ReadBuffers(sources);
        ASSERT_EQ(read.size(), 1);
        ASSERT_EQ(read[0].size(), end);
        const auto& idx = a.Indices(RenderLayer::Solid);
        const unsigned order[4] = {idx[0], idx[1], idx[2], idx[5]};
        std::array<uint8_t, 20> expected{};
        for (unsigned i = 0; i < 4; ++i) {
            PackValidatedHalfPosition(a.Vertices()[order[i]], expected.data());
            ASSERT_FALSE(
                std::memcmp(read[0].data() + uint64_t{chunk.vOff + i} * stride, expected.data(), stride));
        }
        sawHalfPosition = true;
    }
    EXPECT_TRUE(sawHalfPosition);
    g.EndFrame();

    g.Dev().wait_idle();
    meshes.Shutdown();
    g.Shutdown();
}
