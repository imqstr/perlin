#include "client/systems/javashaders/FullOutputs.hpp"

#include <gtest/gtest.h>
#include <string>

namespace {
    using perlin::jshader::FullOutputs;
    using perlin::jshader::ProgramResult;

    const std::string kQuad = "gl_Position = (iris_ProjMat * iris_ModelViewMat * vec4(iris_Position, 1.0));";

    ProgramResult Pass(const std::string& fragment, const std::string& vertex = kQuad) {
        ProgramResult program;
        program.vertex.glsl =
            "void iris_user_main() {\n" + vertex +
            "\n}\nvoid main() {\n    iris_user_main();\n    gl_Position.y = -gl_Position.y;\n}\n";
        program.fragment.glsl = "layout(location = 0) out vec4 iris_FragData0;\n"
                                "layout(location = 1) out vec4 color;\n"
                                "layout(location = 2) out vec3 narrow;\n"
                                "void iris_user_main() {\n" +
                                fragment + "\n}\nvoid main() {\n    iris_user_main();\n}\n";
        program.fragment.drawBuffers = {0, 1, 2};
        return program;
    }
}

TEST(JavaFullOutputs, CountsAssignmentsOnEveryPath) {
    EXPECT_EQ(FullOutputs(Pass("iris_FragData0 = a; color = b; narrow = c;")), 0b011u);
    EXPECT_EQ(FullOutputs(Pass("if (a) { b = c; }\niris_FragData0 = vec4(1.0);")), 0b001u);
    EXPECT_EQ(FullOutputs(Pass("if (a) iris_FragData0 = b; color = c;")), 0b010u);
    EXPECT_EQ(FullOutputs(Pass("if (a) b = c; else iris_FragData0 = b;")), 0u);
    EXPECT_EQ(FullOutputs(Pass("for (int i = 0; i < n; i++) { iris_FragData0 = b; }")), 0u);
    EXPECT_EQ(FullOutputs(Pass("iris_FragData0.rgb = b; q = color == c;")), 0u);
}

TEST(JavaFullOutputs, EarlyEndsAndHiddenNamesCountNothing) {
    EXPECT_EQ(FullOutputs(Pass("if (a) return; iris_FragData0 = b;")), 0u);
    EXPECT_EQ(FullOutputs(Pass("iris_FragData0 = b; if (a) discard;")), 0u);
    EXPECT_EQ(FullOutputs(Pass("vec4 color = b; color = c;")), 0u);
}

TEST(JavaFullOutputs, ADeclarationOfMainCountsNothing) {
    ProgramResult program = Pass("if (a) iris_FragData0 = b;");
    program.fragment.glsl.insert(program.fragment.glsl.find("void iris_user_main"),
                                 "void iris_user_main();\nvoid other() {\n    iris_FragData0 = a;\n}\n");
    EXPECT_EQ(FullOutputs(program), 0u);
}

TEST(JavaFullOutputs, NeedsTheWholeScreenQuad) {
    const std::string writes = "iris_FragData0 = a;";
    EXPECT_EQ(
        FullOutputs(Pass(writes, "gl_Position = vec4(vec4(iris_Position, 1.0).xy * 2.0 - 1.0, 0.0, 1.0);")),
        0b001u);
    EXPECT_EQ(FullOutputs(Pass(writes, kQuad + " gl_Position.xy *= 0.5;")), 0u);
    EXPECT_EQ(FullOutputs(Pass(writes, "if (a) " + kQuad)), 0u);
    EXPECT_EQ(FullOutputs(Pass(writes, "gl_Position = vec4(iris_Position, 1.0);")), 0u);
    ProgramResult program = Pass(writes);
    program.tessellated = true;
    EXPECT_EQ(FullOutputs(program), 0u);
}
