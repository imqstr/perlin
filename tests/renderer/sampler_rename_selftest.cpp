#include "client/systems/javashaders/GlslTokens.hpp"
#include "client/systems/javashaders/SamplerRename.hpp"

#include <gtest/gtest.h>
#include <string>

using namespace perlin::jshader;

TEST(SamplerRename, LocalVariablesShadowSamplers) {
    const auto expectRenamed = [&](const std::string& source, const std::string& expected) {
        auto tokens = glsl::Lex(source);
        RenameShadowedSamplers(tokens);
        const auto result = glsl::Join(tokens, 0, tokens.size());
        EXPECT_EQ(result, expected) << "source: " << source;
    };
    // A shadowing variable takes effect after its initializer and ends at the enclosing scope.
    for (const std::string name : {"tex", "colortex0", "shadowtex0", "depthtex1"}) {
        const std::string uniform = "uniform sampler2D " + name + "; ";
        const std::string local = "iris_local_" + name;
        const std::string sample = "texture(" + name + ", uv)";
        expectRenamed(uniform + "void main(){ vec4 " + name + " = " + sample + "; outColor = " + name + "; }",
                      uniform + "void main(){ vec4 " + local + " = " + sample + "; outColor = " + local +
                          "; }");
        expectRenamed(uniform + "void main(){ vec4 a = " + sample + "; { vec4 " + name + " = " + sample +
                          "; a += " + name + "; } a += " + sample + "; }",
                      uniform + "void main(){ vec4 a = " + sample + "; { vec4 " + local + " = " + sample +
                          "; a += " + local + "; } a += " + sample + "; }");
        expectRenamed(uniform + "vec4 f(vec4 " + name + "){ return " + name + "; } vec4 g(){ return " +
                          sample + "; }",
                      uniform + "vec4 f(vec4 " + local + "){ return " + local + "; } vec4 g(){ return " +
                          sample + "; }");
        expectRenamed(uniform + "void f(){ vec4 a = " + sample + ", " + name + " = " + sample +
                          "; a += " + name + "; }",
                      uniform + "void f(){ vec4 a = " + sample + ", " + local + " = " + sample +
                          "; a += " + local + "; }");
        expectRenamed(
            uniform + "struct S { vec4 " + name + "; }; void f(){ S a; a." + name + " = " + sample + "; }",
            uniform + "struct S { vec4 " + local + "; }; void f(){ S a; a." + local + " = " + sample + "; }");
        expectRenamed(uniform + "void f(){ for(int " + name + " = 0; " + name + " < 3; ++" + name +
                          "){ a += " + name + "; } a += " + sample + "; }",
                      uniform + "void f(){ for(int " + local + " = 0; " + local + " < 3; ++" + local +
                          "){ a += " + local + "; } a += " + sample + "; }");
        expectRenamed(uniform + "void f(){ for(int " + name + "=0; " + name + "<2; ++" + name +
                          ") a+=" + name + "; a+=" + sample + "; }",
                      uniform + "void f(){ for(int " + local + "=0; " + local + "<2; ++" + local +
                          ") a+=" + local + "; a+=" + sample + "; }");
        expectRenamed(uniform + "void f(vec4 " + name + "); void g(){ a=" + sample + "; }",
                      uniform + "void f(vec4 " + local + "); void g(){ a=" + sample + "; }");
        expectRenamed(uniform + "void f(){ vec4 a = mix(vec4(0), " + name + ", 0.5); }",
                      uniform + "void f(){ vec4 a = mix(vec4(0), " + name + ", 0.5); }");
    }
}
