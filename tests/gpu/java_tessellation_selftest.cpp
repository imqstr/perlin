#include "client/systems/javashaders/Transform.hpp"

#include <gtest/gtest.h>

#if PERLIN_TESS_TEST_NATIVE
#include "client/systems/javashaders/GlslangBridge.hpp"
#include "client/systems/javashaders/RhiBackend.hpp"
#endif

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

using namespace perlin::jshader;

namespace {
    ExpandedSource Source(const char* code) {
        ExpandedSource s;
        s.text = code;
        return s;
    }
    std::string Preprocess(const std::string& text, Stage, std::string&) {
        return text;
    }

}

TEST(JavaTessellation, TranslatesFourStages) {
    TransformOptions opts;
    opts.preprocess = Preprocess;
    opts.splitSamplers = true;
    opts.flipVertexY = true;
    opts.zeroToOneDepth = true;
    const auto vs = Source(R"(
#version 450 compatibility
out vec2 uv;
flat out mat3 basis;
flat out uint material;
uniform mat4 gbufferModelView;
void main() { gl_Position = gl_Vertex; uv = gl_MultiTexCoord0.xy; basis = mat3(gbufferModelView); material = 7u; }
)");
    auto tc = Source(R"(
#version 450
layout(vertices = 3) out;
in vec2 uv[];
flat in mat3 basis[];
flat in uint material[];
out vec2 tc_uv[];
flat out mat3 tc_basis[];
flat out uint tc_material[];
patch out float amplitude;
uniform float strength;
void main() {
    gl_out[gl_InvocationID].gl_Position = gl_in[gl_InvocationID].gl_Position;
    tc_uv[gl_InvocationID] = uv[gl_InvocationID];
    tc_basis[gl_InvocationID] = basis[gl_InvocationID];
    tc_material[gl_InvocationID] = material[gl_InvocationID];
    if (gl_InvocationID == 0) {
        amplitude = strength;
        gl_TessLevelOuter[0] = 2.0; gl_TessLevelOuter[1] = 2.0; gl_TessLevelOuter[2] = 2.0;
        gl_TessLevelInner[0] = 2.0;
    }
}
)");
    auto te = Source(R"(
#version 450
layout(triangles, equal_spacing, ccw) in;
in vec2 tc_uv[];
flat in mat3 tc_basis[];
flat in uint tc_material[];
patch in float amplitude;
out vec2 texcoord;
flat out mat3 normalMatrix;
flat out uint surface;
uniform sampler2D displacement;
uniform float strength;
void main() {
    texcoord = tc_uv[0] * gl_TessCoord.x + tc_uv[1] * gl_TessCoord.y + tc_uv[2] * gl_TessCoord.z;
    normalMatrix = tc_basis[0]; surface = tc_material[0];
    gl_Position = gl_in[0].gl_Position * gl_TessCoord.x + gl_in[1].gl_Position * gl_TessCoord.y + gl_in[2].gl_Position * gl_TessCoord.z;
    gl_Position.y += amplitude * strength * textureLod(displacement, texcoord, 0.0).r;
}
)");
    const auto fs = Source(R"(
#version 450
in vec2 texcoord;
flat in mat3 normalMatrix;
flat in uint surface;
uniform sampler2D albedo;
layout(location = 0) out vec4 color;
void main() { color = texture(albedo, texcoord) * vec4(normalMatrix[0], float(surface)); }
)");
    auto p = TransformProgram(vs, fs, opts, &tc, &te);
    EXPECT_TRUE(p.ok()) << p.Error().c_str();
    EXPECT_TRUE(p.tessellated) << "four linked stages";
    EXPECT_EQ(p.patchControlPoints, 3);
    EXPECT_EQ(p.Stages().size(), 4);
    if (p.ok()) {
        EXPECT_TRUE(p.vertex.glsl.contains("flat out mat3 basis;")) << "native matrix output";
        EXPECT_TRUE(p.tessControl.glsl.contains("flat in mat3 basis[];")) << "per-vertex matrix array";
        EXPECT_TRUE(p.tessControl.glsl.contains("patch out float amplitude;")) << "patch output";
        EXPECT_TRUE(p.tessEvaluation.glsl.contains("patch in float amplitude;")) << "patch input";
        EXPECT_LT(p.tessControl.glsl.find("layout(vertices = 3) out;"),
                  p.tessControl.glsl.find("out vec2 tc_uv"))
            << "layout before output arrays";
        EXPECT_FALSE(p.vertex.glsl.contains("gl_Position.y = -gl_Position.y"))
            << "vertex remains in source clip space";
        EXPECT_TRUE(p.tessEvaluation.glsl.contains("gl_Position.y = -gl_Position.y"))
            << "evaluation flips Y exactly once";
        EXPECT_TRUE(p.tessEvaluation.glsl.contains("gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5"))
            << "evaluation remaps depth";
        EXPECT_EQ(p.uniformRegs, 5) << "uniform declared in two tess stages shares one register";
        ASSERT_EQ(p.tessEvaluation.samplers.size(), 1) << "samplers use shared binding space";
        ASSERT_EQ(p.fragment.samplers.size(), 1);
        EXPECT_NE(p.tessEvaluation.samplers[0].binding, p.fragment.samplers[0].binding);
        for (const StageResult* stage : p.Stages()) {
            EXPECT_EQ(stage->uniforms.size(), p.uniforms.size()) << "shared uniform layout";
            EXPECT_FALSE(stage->glsl.contains("/*VARYING_IN*/")) << "no unresolved markers";
            EXPECT_FALSE(stage->glsl.contains("/*VARYING_OUT*/"));
        }
    }
#if PERLIN_TESS_TEST_NATIVE
    auto nativeOpts = opts;
    nativeOpts.preprocess = PreprocessGlsl;
    const auto native = TransformProgram(vs, fs, nativeOpts, &tc, &te);
    EXPECT_TRUE(native.ok()) << native.Error().c_str();
    if (native.ok()) {
        auto compiled = BuildRhiProgram(native, RhiShaderKind::SpirV, {});
        EXPECT_TRUE(compiled.ok) << compiled.error.c_str();
        EXPECT_FALSE(compiled.vertex.empty()) << "all SPIR-V stages compiled";
        EXPECT_FALSE(compiled.tessControl.empty());
        EXPECT_FALSE(compiled.tessEvaluation.empty());
        EXPECT_FALSE(compiled.fragment.empty());
        const auto hlsl = BuildRhiProgram(native, RhiShaderKind::Hlsl, {});
        EXPECT_TRUE(hlsl.ok) << hlsl.error.c_str();
        if (hlsl.ok) {
            const std::string hull(hlsl.tessControl.begin(), hlsl.tessControl.end());
            const std::string domain(hlsl.tessEvaluation.begin(), hlsl.tessEvaluation.end());
            EXPECT_TRUE(hull.contains("[domain(\"tri\")]")) << "native HLSL hull entry point";
            EXPECT_TRUE(hull.contains("[outputcontrolpoints(3)]"));
            EXPECT_TRUE(hull.contains("[patchconstantfunc("));
            EXPECT_TRUE(domain.contains("[domain(\"tri\")]")) << "native HLSL domain entry point";
            EXPECT_TRUE(domain.contains("OutputPatch<"));
        }
#ifdef _WIN32
        const auto dxbc = BuildRhiProgram(native, RhiShaderKind::Dxbc, SystemDxbcCompiler());
        EXPECT_TRUE(dxbc.ok) << dxbc.error.c_str();
        EXPECT_FALSE(dxbc.tessControl.empty()) << "native DXBC hull/domain bytecode";
        EXPECT_FALSE(dxbc.tessEvaluation.empty());
#ifdef PERLIN_TEST_RUNTIME_DXC
        const auto dxil = BuildRhiProgram(native, RhiShaderKind::Dxbc, SystemDxbcCompiler(true));
        EXPECT_TRUE(dxil.ok) << dxil.error.c_str();
        EXPECT_FALSE(dxil.tessControl.empty()) << "native DXIL hull/domain bytecode";
        EXPECT_FALSE(dxil.tessEvaluation.empty());
#endif
#endif
    }
#endif
    EXPECT_FALSE(TransformProgram(vs, fs, opts, &tc, nullptr).ok()) << "missing evaluation stage rejected";
    auto broken = te;
    broken.text.replace(broken.text.find("tc_uv[]"), 7, "missing[]");
    EXPECT_FALSE(TransformProgram(vs, fs, opts, &tc, &broken).ok()) << "unmatched input rejected";
    broken = te;
    broken.text.replace(broken.text.find("triangles"), 9, "quads");
    EXPECT_FALSE(TransformProgram(vs, fs, opts, &tc, &broken).ok())
        << "quad domain rejected on triangle mesh";
    broken = tc;
    broken.text.replace(broken.text.find("vertices = 3"), 12, "vertices = 4");
    EXPECT_FALSE(TransformProgram(vs, fs, opts, &broken, &te).ok()) << "non-three control output rejected";
    // Fixed-size patch arrays occupy multiple locations, unlike the outer
    // per-control-point array. A following varying must not overlap them.
    auto patchControl = tc;
    auto patchEvaluation = te;
    const auto replaceOnce = [](std::string& text, const std::string& from, const std::string& to) {
        text.replace(text.find(from), from.size(), to);
    };
    replaceOnce(patchControl.text, "patch out float amplitude;",
                "patch out float amplitude[3]; patch out vec2 extra;");
    replaceOnce(patchControl.text, "amplitude = strength;",
                "amplitude[0] = strength; amplitude[1] = 2.0; amplitude[2] = 3.0; extra = vec2(1.0);");
    replaceOnce(patchEvaluation.text, "patch in float amplitude;",
                "patch in float amplitude[3]; patch in vec2 extra;");
    replaceOnce(patchEvaluation.text, "amplitude * strength", "(amplitude[0] + extra.x) * strength");
    const auto arrays = TransformProgram(vs, fs, opts, &patchControl, &patchEvaluation);
    EXPECT_TRUE(arrays.ok()) << arrays.Error().c_str();
    if (arrays.ok()) {
        EXPECT_TRUE(arrays.tessControl.glsl.contains("patch out float amplitude[3];"))
            << "patch array retained";
        EXPECT_TRUE(arrays.tessEvaluation.glsl.contains("patch in float amplitude[3];"))
            << "patch array linked";
    }
    auto wrongArray = patchEvaluation;
    replaceOnce(wrongArray.text, "amplitude[3]", "amplitude[2]");
    EXPECT_FALSE(TransformProgram(vs, fs, opts, &patchControl, &wrongArray).ok())
        << "patch array length mismatch rejected";
    auto locatedVs = vs;
    auto locatedTc = tc;
    replaceOnce(locatedVs.text, "out vec2 uv;", "layout(location = 8) out vec2 uv;");
    replaceOnce(locatedTc.text, "in vec2 uv[];", "layout(location = 8) in vec2 otherUV[];");
    replaceOnce(locatedTc.text, "= uv[", "= otherUV[");
    EXPECT_TRUE(TransformProgram(locatedVs, fs, opts, &locatedTc, &te).ok())
        << "explicit locations link renamed inputs";
    auto duplicate = locatedTc;
    replaceOnce(duplicate.text, "in vec2 otherUV[];",
                "in vec2 otherUV[]; layout(location = 8) in vec2 repeated[];");
    EXPECT_FALSE(TransformProgram(locatedVs, fs, opts, &duplicate, &te).ok())
        << "duplicate input location rejected";
    auto failed = vs;
    failed.ok = false;
    failed.error = "missing vertex include";
    EXPECT_TRUE(TransformProgram(failed, fs, opts, &tc, &te).Error().contains(failed.error))
        << "vertex include error retained";
    failed = tc;
    failed.ok = false;
    failed.error = "missing control include";
    EXPECT_TRUE(TransformProgram(vs, fs, opts, &failed, &te).Error().contains(failed.error))
        << "control include error retained";
    EXPECT_FALSE(TransformProgram({}, fs, opts, &tc, &te).ok()) << "missing explicit vertex stage rejected";
    ProgramSource emptyStage;
    emptyStage.hasTessControlFile = true;
    EXPECT_TRUE(emptyStage.HasTessellation())
        << "empty declared control stage remains a tessellation program";
#if PERLIN_TESS_TEST_NATIVE
    if (arrays.ok()) {
        auto nativeOpts = opts;
        nativeOpts.preprocess = PreprocessGlsl;
        const auto nativeArrays = TransformProgram(vs, fs, nativeOpts, &patchControl, &patchEvaluation);
        EXPECT_TRUE(nativeArrays.ok()) << nativeArrays.Error().c_str();
        if (nativeArrays.ok()) {
            const auto compiled = BuildRhiProgram(nativeArrays, RhiShaderKind::SpirV, {});
            EXPECT_TRUE(compiled.ok) << compiled.error.c_str();
        }
    }
#endif
    const auto basic = TransformProgram(
        Source(
            "#version 120\nvarying vec2 uv; void main() { gl_Position = gl_Vertex; uv = gl_MultiTexCoord0.xy; }"),
        Source("#version 120\nvarying vec2 uv; void main() { gl_FragColor = vec4(uv,0,1); }"), opts);
    EXPECT_TRUE(basic.ok()) << "ordinary pipeline unchanged";
    EXPECT_FALSE(basic.tessellated);
    EXPECT_TRUE(basic.vertex.glsl.contains("gl_Position.y = -gl_Position.y"));
}
