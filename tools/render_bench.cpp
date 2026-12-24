#include "client/systems/gfx/Frustum.hpp"
#include "client/systems/renderer/SoftwareRayVolume.hpp"
#include "client/systems/gfx/Tessellator.hpp"
#include "client/systems/renderer/gpu/context/RenderContextRhi.hpp"

#include "scene_test/Crowd.hpp"
#include "scene_test/Samples.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numeric>
#include <vector>

#if __has_include("client/systems/renderer/gpu/terrain/GpuTerrain.hpp")
#define BENCH_HAS_TERRAIN 1
#endif

using namespace perlin;

namespace perlin {
    void TestSetBundledPack(bool on);
    void TestSetPathTracing(bool on);
}

namespace {
    bool cave = false;

    uint32_t Hash(int x, int y, int z) {
        uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u +
                     static_cast<uint32_t>(z) * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }
    float Value(float x, float z) {
        const int ix = static_cast<int>(std::floor(x)), iz = static_cast<int>(std::floor(z));
        const float fx = x - ix, fz = z - iz;
        const auto v = [&](int a, int b) {
            return (Hash(a, 0, b) & 0xFFFF) / 65535.0f;
        };
        const float sx = fx * fx * (3 - 2 * fx), sz = fz * fz * (3 - 2 * fz);
        const float a = v(ix, iz) + (v(ix + 1, iz) - v(ix, iz)) * sx;
        const float b = v(ix, iz + 1) + (v(ix + 1, iz + 1) - v(ix, iz + 1)) * sx;
        return a + (b - a) * sz;
    }
    int Height(int x, int z) {
        if (cave)
            return 80;
        const float h = Value(x / 48.0f, z / 48.0f) * 40.0f + Value(x / 13.0f, z / 13.0f) * 8.0f;
        return 40 + static_cast<int>(h);
    }
    bool Solid(int x, int y, int z, int h) {
        if (y < -64 || y >= h)
            return false;
        // Enclosed chamber with stepped walls and a rough ceiling. The
        // camera stays inside the open center throughout its orbit.
        if (cave) {
            const int rough = static_cast<int>(Hash(x >> 1, 0, z >> 1) & 3);
            return y <= 57 + rough || y >= 75 - rough || x * x + z * z > 360 + rough * 40;
        }
        const uint32_t cell = Hash(x >> 3, y >> 3, z >> 3);
        return y < -60 || (cell & 0xFF) > 22 || y > h - 4;
    }

    void Face(Tessellator& t, int dir, float x, float y, float z, RenderLayer layer) {
        static const float axes[6][2][3] = {{{0, 0, 1}, {0, 1, 0}}, {{0, 1, 0}, {0, 0, 1}},
                                            {{1, 0, 0}, {0, 0, 1}}, {{0, 0, 1}, {1, 0, 0}},
                                            {{0, 1, 0}, {1, 0, 0}}, {{1, 0, 0}, {0, 1, 0}}};
        static const float origin[6][3] = {{1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {0, 0, 0}, {0, 0, 1}, {0, 0, 0}};
        const float* a = axes[dir][0];
        const float* b = axes[dir][1];
        const float p[3] = {x + origin[dir][0], y + origin[dir][1], z + origin[dir][2]};
        const float v[4][3] = {{p[0], p[1], p[2]},
                               {p[0] + a[0], p[1] + a[1], p[2] + a[2]},
                               {p[0] + a[0] + b[0], p[1] + a[1] + b[1], p[2] + a[2] + b[2]},
                               {p[0] + b[0], p[1] + b[1], p[2] + b[2]}};
        const float c[4][3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}};
        const float uv[4][2] = {{0, 0}, {0.01f, 0}, {0.01f, 0.01f}, {0, 0.01f}};
        t.SetLayer(layer);
        t.AddQuad(v, c, uv, false, 0.0f, cave && y < 79 ? 0.0f : 15.0f);
    }

    void Mesh(Tessellator& t, int cx, int cz) {
        int heights[18][18];
        for (int dz = 0; dz < 18; dz++)
            for (int dx = 0; dx < 18; dx++)
                heights[dz][dx] = Height(cx * 16 + dx - 1, cz * 16 + dz - 1);
        t.Begin();
        static const int d[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (int sy = -4; sy < 8; sy++) {
            t.EnterSection(sy);
            for (int lz = 0; lz < 16; lz++)
                for (int lx = 0; lx < 16; lx++) {
                    const int x = cx * 16 + lx, z = cz * 16 + lz, h = heights[lz + 1][lx + 1];
                    for (int y = sy * 16; y < sy * 16 + 16 && y < h; y++) {
                        if (!Solid(x, y, z, h))
                            continue;
                        for (int f = 0; f < 6; f++) {
                            const int nx = lx + d[f][0], nz = lz + d[f][2], ny = y + d[f][1];
                            if (!Solid(x + d[f][0], ny, z + d[f][2], heights[nz + 1][nx + 1]))
                                Face(t, f, static_cast<float>(x), static_cast<float>(y),
                                     static_cast<float>(z),
                                     (Hash(x, y, z) & 7) == 0 ? RenderLayer::CutoutCull : RenderLayer::Solid);
                        }
                    }
                    if (h - 1 >= sy * 16 && h - 1 < sy * 16 + 16 && (Hash(x, h, z) & 15) == 0) {
                        const float c[4][3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}};
                        const float uv[4][2] = {{0, 0}, {0.01f, 0}, {0.01f, 0.01f}, {0, 0.01f}};
                        const float fx = static_cast<float>(x), fy = static_cast<float>(h),
                                    fz = static_cast<float>(z);
                        const float q0[4][3] = {
                            {fx, fy, fz}, {fx + 1, fy, fz + 1}, {fx + 1, fy + 1, fz + 1}, {fx, fy + 1, fz}};
                        const float q1[4][3] = {
                            {fx + 1, fy, fz}, {fx, fy, fz + 1}, {fx, fy + 1, fz + 1}, {fx + 1, fy + 1, fz}};
                        t.SetLayer(RenderLayer::Cutout);
                        t.AddQuad(q0, c, uv, false, 0.0f, 15.0f);
                        t.AddQuad(q1, c, uv, false, 0.0f, 15.0f);
                    }
                    if (h < 62 && sy * 16 <= 61 && 61 < sy * 16 + 16)
                        Face(t, 2, static_cast<float>(x), 61.0f, static_cast<float>(z),
                             RenderLayer::Translucent);
                }
        }
        t.End();
    }

    FrameParams MakeFrame(const glm::vec3& eye, const glm::vec3& target, uint32_t w, uint32_t h, float time) {
        FrameParams f{};
        const glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0, 1, 0));
        const glm::mat4 proj = glm::perspectiveRH_ZO(
            glm::radians(70.0f), static_cast<float>(w) / static_cast<float>(h), 0.05f, 1024.0f);
        const glm::mat4 vp = proj * view;
        std::memcpy(f.viewProjection, glm::value_ptr(vp), sizeof(f.viewProjection));
        std::memcpy(f.skyViewProjection, glm::value_ptr(vp), sizeof(f.skyViewProjection));
        std::memcpy(f.view, glm::value_ptr(view), sizeof(f.view));
        std::memcpy(f.projection, glm::value_ptr(proj), sizeof(f.projection));
        f.cameraPosition[0] = eye.x;
        f.cameraPosition[1] = eye.y;
        f.cameraPosition[2] = eye.z;
        f.fogColor[2] = f.fogColor[3] = 1.0f;
        f.environmentalFogStart = f.renderDistanceFogStart = 1000.0f;
        f.environmentalFogEnd = f.renderDistanceFogEnd = f.skyFogEnd = f.cloudFogEnd = 2000.0f;
        f.renderScale = 1.0f;
        f.timeSeconds = time;
        std::memset(f.lightmap, 255, sizeof(f.lightmap));
        return f;
    }

    // Fixed camera orbit within a resident snapshot. Use the same terrain
    // generator as the mesh so reflection and visibility rays hit the scene.
    constexpr std::array<int, 3> origin{-32, 32, -32};
    std::vector<rayvolume::Cell> Snapshot() {
        using namespace rayvolume;
        std::vector<Cell> volume(kPixels);
        for (int z = 0; z < kSide; ++z)
            for (int x = 0; x < kSide; ++x) {
                const int wx = origin[0] + x, wz = origin[2] + z, h = Height(wx, wz);
                for (int y = 0; y < kSide; ++y) {
                    const int wy = origin[1] + y;
                    if (Solid(wx, wy, wz, h))
                        volume[Index(x, y, z)] = Encode(CellKind::Solid);
                    else if (wy >= h && wy < 62)
                        volume[Index(x, y, z)] = Encode(CellKind::Transmissive);
                }
            }
        for (int z = 0; z < kSide; z += 16)
            for (int x = 0; x < kSide; x += 16)
                MarkEmptyBricks(volume.data(), x, z);
        return volume;
    }

    struct Summary {
        double mean, p50, p99, worst, low;
    };
    Summary Summarize(std::vector<double> v) {
        std::sort(v.begin(), v.end());
        const double mean = std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size());
        const auto count = std::max<size_t>(1, v.size() / 100);
        const double slowMs = std::accumulate(v.end() - static_cast<std::ptrdiff_t>(count), v.end(), 0.0);
        return {mean, v[v.size() / 2], v[std::min(v.size() - 1, v.size() * 99 / 100)], v.back(),
                slowMs > 0 ? 1000.0 * count / slowMs : 0.0};
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(
            stderr,
            "usage: render_bench <pack> [radius] [frames] [remesh per frame] [api] [PT quality 0..3 or -1 for stock] [width] [height] [cave]\n");
        return 2;
    }
    const int radius = argc > 2 ? std::atoi(argv[2]) : 16;
    const int frames = argc > 3 ? std::atoi(argv[3]) : 300;
    const int remesh = argc > 4 ? std::atoi(argv[4]) : 4;
    const int quality = argc > 6 ? std::atoi(argv[6]) : -1;
    const bool pt = quality >= 0;
    cave = argc > 9 && std::strcmp(argv[9], "cave") == 0;
    if (argc > 9 && (!pt || !cave))
        return 2;
    const int width = argc > 7 ? std::atoi(argv[7]) : 1920;
    const int height = argc > 8 ? std::atoi(argv[8]) : 1080;
    if (frames <= 0 || frames > 10000000 || radius < (pt ? 2 : 0) || radius > 128 || remesh < 0 ||
        quality < -1 || quality > 3 || width < 1 || height < 1 || width > 16384 || height > 16384) {
        std::fprintf(stderr, "Invalid benchmark arguments. PT needs at least radius 2.\n");
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    const std::vector<uint8_t> pack{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    gpu::GpuSettings settings;
    settings.api = conduit::api_from_id(argc > 5 ? argv[5] : "null");
    settings.width = static_cast<uint32_t>(width);
    settings.height = static_cast<uint32_t>(height);
    settings.offscreen = true;
    RenderContext_rhi ctx;
    std::string error;
    if (!ctx.InitializeOffscreen(settings, pack, &error)) {
        std::printf("no device: %s\n", error.c_str());
        return 1;
    }
    std::vector<rayvolume::Cell> volume;
    if (pt) {
        TestSetBundledPack(true);
        TestSetPathTracing(true);
        if (!ctx.ReloadShaders() || !ctx.ShaderStatus().starts_with("RTX software:")) {
            std::fprintf(stderr, "Native PT unavailable in this pack or backend.\n");
            return 1;
        }
        volume = Snapshot();
        std::printf("scene %s\n", cave ? "cave" : "shore");
    }
    std::printf("renderer %s, %dx%d, quality %d, radius %d, frames %d, remesh %d\n",
                ctx.RendererName().c_str(), width, height, quality, radius, frames, remesh);
    std::vector<uint8_t> tile(16 * 16 * 4, 255);
    ctx.UploadAtlas(tile.data(), 16, 1);
    ctx.SetChunkCullRadius(radius);

    struct Built {
        int cx, cz;
        Tessellator tess;
    };
    std::vector<Built> world;
    const auto t0 = std::chrono::steady_clock::now();
    size_t quads = 0;
    for (int cz = -radius; cz <= radius; cz++)
        for (int cx = -radius; cx <= radius; cx++) {
            if (cx * cx + cz * cz > (radius + 1) * (radius + 1))
                continue;
            world.push_back({cx, cz, {}});
            Mesh(world.back().tess, cx, cz);
            quads += world.back().tess.Vertices().size() / 4;
        }
    uint64_t version = 1;
    for (Built& b : world)
        ctx.UpdateChunkMesh(b.cx, b.cz, b.tess, version++);
    const double meshSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("world: %zu chunks, %.1fM quads, meshed in %.1f s\n", world.size(), quads / 1e6, meshSeconds);

    std::vector<double> frameMs, updateMs, drawMs, endMs, uiMs, totalMs;
    for (auto* samples : {&frameMs, &updateMs, &drawMs, &endMs, &uiMs, &totalMs})
        samples->reserve(static_cast<size_t>(frames));
    const int actors = scene_test::Setting("PERLIN_SCENE_TEST_ENTITIES", 0, 0, 50000);
    scene_test::Crowd crowd;
    const int uiDraws = std::getenv("BENCH_UI") ? std::atoi(std::getenv("BENCH_UI")) : 0;
    const UiVertex box[4] = {{0, 0, 0, 0xFFFFFFFFu, 0, 0},
                             {1, 0, 0, 0xFFFFFFFFu, 1, 0},
                             {1, 1, 0, 0xFFFFFFFFu, 1, 1},
                             {0, 1, 0, 0xFFFFFFFFu, 0, 1}};
    const uint32_t boxIdx[6] = {0, 1, 2, 0, 2, 3};
    const uint32_t uiMesh = ctx.UiCreateMesh(box, 4, boxIdx, 6);
    std::vector<uint32_t> skins;
    for (int i = 0; i < 8; i++)
        skins.push_back(ctx.UiCreateTexture(16, 16, tile.data(), false));
    uint64_t gpuIndices = 0, gpuFaceIndices = 0, cpuIndices = 0, gpuCommands = 0;
    double acquireMs = 0, selectionMs = 0, submitMs = 0;
    size_t cursor = 0;
    const int warmup = pt ? 60 : 20;
    for (int i = 0; i < frames + warmup; i++) {
        const float a = static_cast<float>(i) * 0.02f;
        const glm::vec3 eye =
            actors ? glm::vec3(0, 108, 0)
            : pt   ? glm::vec3(std::cos(a) * 10.0f, 69.0f + std::sin(a * 3.0f) * 2.0f, std::sin(a) * 10.0f)
                   : glm::vec3(std::cos(a) * radius * 4.0f, 90.0f + std::sin(a * 3.0f) * 10.0f,
                               std::sin(a) * radius * 4.0f);
        const glm::vec3 target =
            actors ? glm::vec3(0, 99, 54) : eye + glm::vec3(-std::sin(a), pt ? -0.55f : -0.25f, std::cos(a));
        FrameParams f =
            MakeFrame(eye, target, settings.width, settings.height, 1.0f + static_cast<float>(i) / 60.0f);

        if (pt) {
            f.sky.enabled = true;
            f.sky.sunAngle = 0.6f;
            f.shadowQuality = 1;
            f.waterTile = 0;
            f.lavaTile = f.lavaFlowTile = f.waterFlowTile = -1;
            for (int slot : {3, 4, 5, 8, 27, 32, 34})
                f.packSettings[slot] = 1.0f;
            f.packSettings[19] = 1.5f;
            f.packSettings[20] = 0.65f;
            f.packSettings[33] = 0.8f;
            f.packSettings[35] = static_cast<float>(quality);
        }
        const auto u0 = std::chrono::steady_clock::now();
        for (int k = 0; k < remesh && !world.empty(); k++) {
            Built& b = world[cursor++ % world.size()];
            ctx.UpdateChunkMesh(b.cx, b.cz, b.tess, version++);
        }
        const auto f0 = std::chrono::steady_clock::now();
        f.measureFrameStages = true;
        ctx.BeginFrame(f);
        if (pt) {
            if (!ctx.WantsRayVolume()) {
                std::fprintf(stderr, "Native PT stopped during benchmark.\n");
                return 1;
            }
            ctx.SetRayVolume(origin, 1, {reinterpret_cast<const uint8_t*>(volume.data()), rayvolume::kBytes});
        }
        const auto d0 = std::chrono::steady_clock::now();
        ctx.DrawChunkMeshes(Frustum::FromViewProjection(glm::make_mat4(f.viewProjection)), eye.x, eye.z);
        const auto d1 = std::chrono::steady_clock::now();
        for (int k = 0; k < actors; ++k)
            if (!crowd.Submit(ctx, k, actors, f.timeSeconds, skins[k % skins.size()])) {
                std::fprintf(stderr, "Could not allocate actor mesh %d on frame %d\n", k, i);
                return 1;
            }
        for (int k = 0; k < uiDraws; k++) {
            UiDraw d;
            d.material = DrawMaterial::Entity;
            d.mesh = uiMesh;
            d.texture = skins[static_cast<size_t>(k / std::max(1, uiDraws / 8)) % skins.size()];
            d.depth = true;
            const glm::mat4 m =
                glm::translate(glm::mat4(1.0f), glm::vec3((k % 64) - 32.0f, 70.0f, (k / 64) - 16.0f));
            std::memcpy(d.model, glm::value_ptr(m), 64);
            ctx.UiSubmit(UiLayer::World, d);
        }
        const auto u1 = std::chrono::steady_clock::now();
        ctx.EndFrame();
        const auto f1 = std::chrono::steady_clock::now();
        if (i < warmup)
            continue;
        const auto work = ctx.LastGpuWork();
        acquireMs += work.beginAcquireMs;
        selectionMs += work.selectionMs;
        submitMs += work.submitMs;
        totalMs.push_back(std::chrono::duration<double, std::milli>(f1 - u0).count());
        updateMs.push_back(std::chrono::duration<double, std::milli>(f0 - u0).count());
        frameMs.push_back(std::chrono::duration<double, std::milli>(f1 - f0).count());
        drawMs.push_back(std::chrono::duration<double, std::milli>(d1 - d0).count());
        endMs.push_back(std::chrono::duration<double, std::milli>(f1 - u1).count());
        uiMs.push_back(std::chrono::duration<double, std::milli>(u1 - d1).count());
#ifdef BENCH_HAS_TERRAIN
        if (!pt && i % 10 == 0 && ctx.Terrain().Ready()) {
            gpu::GpuTerrain::FrameInput fi;
            fi.frustum = Frustum::FromViewProjection(glm::make_mat4(f.viewProjection));
            fi.camera[0] = eye.x;
            fi.camera[1] = eye.y;
            fi.camera[2] = eye.z;
            fi.cullRadius = radius;
            const auto all = ctx.Terrain().RunReference(fi, false);
            const auto faced = ctx.Terrain().RunReference(fi, true);
            gpuIndices += all.indices;
            gpuFaceIndices += faced.indices;
            gpuCommands += faced.commands;
            cpuIndices += ctx.CpuOpaqueIndices();
        }
#endif
    }
    const Summary total = Summarize(totalMs);
    std::printf(
        "offscreen submission including uploads: mean %.3f ms, p99 %.3f ms, %.1f fps, 1%% low %.1f fps\n",
        total.mean, total.p99, 1000.0 / total.mean, total.low);
    const Summary fs = Summarize(frameMs), us = Summarize(updateMs), ds = Summarize(drawMs),
                  es = Summarize(endMs);
    std::printf("terrain cull+build ms: mean %.3f  p99 %.3f  worst %.3f\n", ds.mean, ds.p99, ds.worst);
    std::printf(
        "mean CPU ms for frame begin/acquire %.4f, terrain selection %.4f, graphics flush/submit %.4f\n",
        acquireMs / frames, selectionMs / frames, submitMs / frames);
    std::printf("record+submit ms: mean %.3f  p99 %.3f  worst %.3f\n", es.mean, es.p99, es.worst);
    if (actors)
        std::printf("animated proxies/frame %d, total compute %zu, CPU %zu including warmup\n", actors,
                    crowd.compute, crowd.cpu);
    if (uiDraws || actors) {
        const Summary ui = Summarize(uiMs);
        std::printf("entity submit ms (%d draws): mean %.3f  p99 %.3f\n", uiDraws + actors, ui.mean, ui.p99);
    }
    std::printf("frame ms: mean %.3f  p50 %.3f  p99 %.3f  worst %.3f\n", fs.mean, fs.p50, fs.p99, fs.worst);
    std::printf("remesh upload ms: mean %.3f  p99 %.3f  worst %.3f\n", us.mean, us.p99, us.worst);
#ifdef BENCH_HAS_TERRAIN
    if (gpuIndices) {
        const auto& st = ctx.Terrain().GetStats();
        std::printf("gpu records %u, buckets %u, occlusion %d\n", st.records, st.buckets,
                    st.occlusion ? 1 : 0);
        std::printf(
            "opaque triangles/frame: cpu path %.2fM, gpu frustum %.2fM, gpu + facing %.2fM (%.0f%% fewer)\n",
            cpuIndices / 3.0 / (frames / 10.0) / 1e6, gpuIndices / 3.0 / (frames / 10.0) / 1e6,
            gpuFaceIndices / 3.0 / (frames / 10.0) / 1e6,
            100.0 * (1.0 - static_cast<double>(gpuFaceIndices) / static_cast<double>(gpuIndices)));
        std::printf("indirect commands/frame: %.0f\n", gpuCommands / (frames / 10.0));
    }
#endif
    std::printf("RESULT frame=%.3f draw=%.3f draw_p99=%.3f end=%.3f\n", fs.mean, ds.mean, ds.p99, es.mean);
    return 0;
}
