#include "client/systems/javashaders/GlslTokens.hpp"
#include "client/systems/javashaders/SamplerRename.hpp"

#include <cstdio>
#include <string>

using namespace perlin::jshader;

int main() {
    int failures = 0;
    const auto check = [&](const std::string& source, const std::string& expected) {
        auto tokens = glsl::Lex(source);
        RenameShadowedSamplers(tokens);
        const auto result = glsl::Join(tokens, 0, tokens.size());
        if (result != expected) {
            ++failures;
            std::fprintf(stderr, "source: %s\nexpected: %s\nactual: %s\n", source.c_str(), expected.c_str(),
                         result.c_str());
        }
    };
    // A shadowing variable takes effect after its initializer and ends at the enclosing scope.
    for (const std::string name : {"tex", "colortex0", "shadowtex0", "depthtex1"}) {
        const std::string uniform = "uniform sampler2D " + name + "; ";
        const std::string local = "iris_local_" + name;
        const std::string sample = "texture(" + name + ", uv)";
        check(uniform + "void main(){ vec4 " + name + " = " + sample + "; outColor = " + name + "; }",
              uniform + "void main(){ vec4 " + local + " = " + sample + "; outColor = " + local + "; }");
        check(uniform + "void main(){ vec4 a = " + sample + "; { vec4 " + name + " = " + sample +
                  "; a += " + name + "; } a += " + sample + "; }",
              uniform + "void main(){ vec4 a = " + sample + "; { vec4 " + local + " = " + sample +
                  "; a += " + local + "; } a += " + sample + "; }");
        check(uniform + "vec4 f(vec4 " + name + "){ return " + name + "; } vec4 g(){ return " + sample +
                  "; }",
              uniform + "vec4 f(vec4 " + local + "){ return " + local + "; } vec4 g(){ return " + sample +
                  "; }");
        check(uniform + "void f(){ vec4 a = " + sample + ", " + name + " = " + sample + "; a += " + name +
                  "; }",
              uniform + "void f(){ vec4 a = " + sample + ", " + local + " = " + sample + "; a += " + local +
                  "; }");
        check(uniform + "struct S { vec4 " + name + "; }; void f(){ S a; a." + name + " = " + sample + "; }",
              uniform + "struct S { vec4 " + local + "; }; void f(){ S a; a." + local + " = " + sample +
                  "; }");
        check(uniform + "void f(){ for(int " + name + " = 0; " + name + " < 3; ++" + name +
                  "){ a += " + name + "; } a += " + sample + "; }",
              uniform + "void f(){ for(int " + local + " = 0; " + local + " < 3; ++" + local +
                  "){ a += " + local + "; } a += " + sample + "; }");
        check(uniform + "void f(){ for(int " + name + "=0; " + name + "<2; ++" + name + ") a+=" + name +
                  "; a+=" + sample + "; }",
              uniform + "void f(){ for(int " + local + "=0; " + local + "<2; ++" + local + ") a+=" + local +
                  "; a+=" + sample + "; }");
        check(uniform + "void f(vec4 " + name + "); void g(){ a=" + sample + "; }",
              uniform + "void f(vec4 " + local + "); void g(){ a=" + sample + "; }");
        check(uniform + "void f(){ vec4 a = mix(vec4(0), " + name + ", 0.5); }",
              uniform + "void f(){ vec4 a = mix(vec4(0), " + name + ", 0.5); }");
    }
    std::printf("sampler_rename_selftest: %d failures\n", failures);
    return failures ? 1 : 0;
}
