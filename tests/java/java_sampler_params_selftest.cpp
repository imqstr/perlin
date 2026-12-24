#include "client/systems/javashaders/TransformInternal.hpp"

#include <gtest/gtest.h>

using namespace perlin::jshader::transform;
TEST(JavaSamplerParams, SplitsSamplerParameters) {
    auto t = Lex(R"(
uniform sampler2D atlas;
struct Sample { vec4 tex; };
Sample readSample(sampler2D tex, vec2 uv) {
    Sample r; r.tex = texture2D(tex, uv); return r;
}
vec4 readColor(sampler2D tex, vec2 uv) { return texture2D(tex, uv); }
vec4 readColor(vec2 uv, sampler2D tex) { return texture2D(tex, uv); }
vec4 readColor(vec4 tex, vec2 uv) { return tex; }
vec4 forwardSample(sampler2D tex, vec2 uv) { return readColor(tex, uv); }
vec4 other(vec4 tex, vec2 uv) { return readColor(tex, uv); }
void main() { vec4 c = readColor(atlas, vec2(0.0)) + readColor(vec2(0.0), atlas); }
)");
    SplitSamplerParams(t);
    const auto text = Join(t, 0, t.size());
    for (const char* expected : {"Sample readSample(texture2D tex_iris_t, sampler tex_iris_s",
                                 "r.tex = texture2D(sampler2D(tex_iris_t, tex_iris_s), uv)",
                                 "return readColor(tex_iris_t, tex_iris_s, uv)",
                                 "other(vec4 tex, vec2 uv) { return readColor(tex, uv); }",
                                 "readColor(atlas_iris_t, atlas_iris_s, vec2(0.0))",
                                 "readColor(vec2(0.0), atlas_iris_t, atlas_iris_s)"}) {
        ASSERT_TRUE(text.contains(expected)) << "Missing " << expected << "\n" << text;
    }
}
