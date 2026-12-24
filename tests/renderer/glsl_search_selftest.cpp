#include "client/systems/javashaders/TransformInternal.hpp"

#include <gtest/gtest.h>
#include <regex>
#include <string>
#include <vector>

using namespace perlin::jshader;
using namespace perlin::jshader::transform;

TEST(GlslSearch, FindsWhatTheWholeTextSearchFinds) {
    const std::regex block(R"(\bstruct\s+(\w+)\s*\{([^}]*)\})");
    for (const std::string text :
         {"", "struct", "struct A { float a; };", "mystruct A { } struct B{}struct\nC\n{ int c; }",
          "struct A { struct B { int b; } int a; }; struct D { int d; };", "struct A; struct { int x; } y;",
          "struct Open { float a;"}) {
        std::vector<std::string> expected, found;
        for (auto it = std::sregex_iterator(text.begin(), text.end(), block); it != std::sregex_iterator();
             ++it)
            expected.push_back(std::to_string(it->position(0)) + it->str(0) + "|" + it->str(1) + "|" +
                               it->str(2));
        std::smatch match;
        for (size_t at = FindMatch(text, "struct", block, match); at != std::string::npos;
             at = FindMatch(text, "struct", block, match, at + static_cast<size_t>(match.length(0))))
            found.push_back(std::to_string(at) + match.str(0) + "|" + match.str(1) + "|" + match.str(2));
        EXPECT_EQ(found, expected) << text;
    }
}

TEST(GlslSearch, SplitsStructVaryingsAndKeepsRedeclaredGlobals) {
    ExpandedSource vertex, fragment;
    vertex.text = "#version 430\nstruct Data { vec3 a; float b; };\nout vec2 uv;\nout Data data;\n"
                  "void main() { uv = vec2(0.0); data.a = vec3(1.0); gl_Position = vec4(0.0); }\n";
    fragment.text =
        "#version 430\nstruct Data { vec3 a; float b; };\nin vec2 uv;\nin Data data;\n"
        "uniform float frameTime;\nuniform float wetness;\nfloat wetness = 2.0;\nout vec4 color;\n"
        "void main() { float far = 1.0; color = vec4(data.a * frameTime, wetness); }\n";
    TransformOptions options;
    options.preprocess = [](const std::string& text, Stage, std::string&) {
        return text;
    };
    const ProgramResult program = TransformProgram(vertex, fragment, options);
    ASSERT_TRUE(program.ok()) << program.Error();
    EXPECT_TRUE(program.vertex.glsl.contains("layout(location = 0) out vec3 data__a;"))
        << program.vertex.glsl;
    EXPECT_TRUE(program.vertex.glsl.contains("layout(location = 1) out float data__b;"));
    EXPECT_TRUE(program.vertex.glsl.contains("layout(location = 2) out vec2 uv;"));
    EXPECT_TRUE(program.fragment.glsl.contains("float frameTime = iris_u_frameTime.x;"));
    EXPECT_FALSE(program.fragment.glsl.contains("float wetness = iris_u_wetness.x;"));
    EXPECT_TRUE(program.fragment.glsl.contains("float wetness = 2.0;"));
}
