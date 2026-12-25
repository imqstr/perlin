#include "client/systems/renderer/gpu/pack/JavaProgramCache.hpp"

#include <gtest/gtest.h>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace {
    using perlin::gpu::program_cache::Program;

    Program Sample() {
        Program p;
        p.uniformRegs = 7;
        p.fullOutputs = 0b101;
        perlin::jshader::UniformDecl u;
        u.name = "gbufferModelView";
        u.type = "mat4";
        u.arraySize = "";
        u.arrayCount = 1;
        u.reg = 2;
        u.regs = 4;
        u.regsPerElement = 4;
        u.components = 16;
        p.uniforms.push_back(u);
        p.drawBuffers = {0, 1, 3};
        perlin::jshader::RhiSampler s;
        s.name = "colortex0";
        s.slot = 5;
        s.shadow = true;
        p.samplers.push_back(s);
        p.images = {"colorimg0"};
        p.vertex = {1, 2, 3, 4};
        p.fragment = {9, 8, 7};
        return p;
    }

    std::string ReadAll(const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    void WriteAll(const std::filesystem::path& file, const std::string& data) {
        std::ofstream(file, std::ios::binary | std::ios::trunc)
            .write(data.data(), static_cast<std::streamsize>(data.size()));
    }
}

TEST(JavaProgramCache, RoundTripsEveryStage) {
    namespace pc = perlin::gpu::program_cache;
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "perlin_program_cache_selftest";
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = dir / "sample.prog";

    const Program original = Sample();
    pc::Store(file, original);
    const auto loaded = pc::Load(file);
    EXPECT_TRUE(loaded.has_value()) << "stored program loads back";
    if (loaded) {
        EXPECT_EQ(loaded->uniformRegs, original.uniformRegs) << "uniform registers survive";
        EXPECT_EQ(loaded->fullOutputs, original.fullOutputs);
        ASSERT_EQ(loaded->uniforms.size(), 1) << "uniforms survive";
        EXPECT_EQ(loaded->uniforms[0].name, "gbufferModelView");
        EXPECT_EQ(loaded->drawBuffers, original.drawBuffers) << "draw buffers survive";
        ASSERT_EQ(loaded->samplers.size(), 1) << "samplers survive";
        EXPECT_TRUE(loaded->samplers[0].shadow);
        EXPECT_EQ(loaded->samplers[0].slot, 5);
        EXPECT_EQ(loaded->images, original.images) << "images survive";
        EXPECT_EQ(loaded->vertex, original.vertex) << "code survives";
        EXPECT_EQ(loaded->fragment, original.fragment);
    }

    const std::string bytes = ReadAll(file);
    for (size_t keep = 0; keep < bytes.size(); keep++) {
        WriteAll(dir / "cut.prog", bytes.substr(0, keep));
        EXPECT_FALSE(pc::Load(dir / "cut.prog").has_value()) << "every truncation is rejected";
    }

    std::string hostile = bytes;
    const size_t countOffset = sizeof(uint32_t) * 2;
    hostile.replace(countOffset, sizeof(uint32_t), "\xff\xff\xff\xff");
    WriteAll(dir / "hostile.prog", hostile);
    EXPECT_FALSE(pc::Load(dir / "hostile.prog").has_value()) << "an absurd element count is rejected";

    EXPECT_FALSE(pc::Load(dir / "missing.prog").has_value()) << "a missing file is a miss";
    EXPECT_FALSE(pc::Load({}).has_value()) << "an empty path is a miss";

    Program tess = Sample();
    tess.patchControlPoints = 3;
    tess.tessControl = {11, 12, 13, 14};
    tess.tessEvaluation = {21, 22, 23, 24};
    pc::Store(file, tess);
    const auto loadedTess = pc::Load(file);
    ASSERT_TRUE(loadedTess) << "four-stage code and patch size survive";
    EXPECT_EQ(loadedTess->patchControlPoints, 3);
    EXPECT_EQ(loadedTess->tessControl, tess.tessControl);
    EXPECT_EQ(loadedTess->tessEvaluation, tess.tessEvaluation);
    tess.tessControl.clear();
    pc::Store(file, tess);
    EXPECT_FALSE(pc::Load(file)) << "incomplete tessellation cache entry is rejected";

    Program geom = Sample();
    geom.geometry = {31, 32, 33, 34};
    pc::Store(file, geom);
    const auto loadedGeom = pc::Load(file);
    ASSERT_TRUE(loadedGeom) << "geometry payload survives";
    EXPECT_EQ(loadedGeom->geometry, geom.geometry);
    const auto geomBytes = ReadAll(file);
    for (size_t keep = 0; keep < geomBytes.size(); ++keep) {
        WriteAll(dir / "cut.prog", geomBytes.substr(0, keep));
        EXPECT_FALSE(pc::Load(dir / "cut.prog")) << "truncated geometry payload rejected";
    }
    WriteAll(dir / "trailing.prog", geomBytes + "extra");
    EXPECT_FALSE(pc::Load(dir / "trailing.prog")) << "trailing cache bytes rejected";
    geom.patchControlPoints = 3;
    geom.tessControl = {1};
    geom.tessEvaluation = {2};
    pc::Store(file, geom);
    EXPECT_FALSE(pc::Load(file)) << "mixed geometry and tessellation cache rejected";
    perlin::jshader::ExpandedSource vs, fs, gs;
    vs.text = "vertex";
    fs.text = "fragment";
    gs.text = "geometry";
    perlin::jshader::TransformOptions opts;
    const auto plain = pc::PathFor(vs, fs, opts, 0);
    const auto path = pc::PathFor(vs, fs, opts, 0, nullptr, nullptr, &gs);
    gs.text += " changed";
    EXPECT_FALSE(plain.empty()) << "geometry stages participate in cache key";
    EXPECT_NE(path, plain);
    EXPECT_NE(path, pc::PathFor(vs, fs, opts, 0, nullptr, nullptr, &gs));
    std::filesystem::remove_all(dir);
}
