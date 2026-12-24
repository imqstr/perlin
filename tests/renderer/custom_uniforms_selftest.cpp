#include "client/systems/javashaders/UniformTable.hpp"

#include <gtest/gtest.h>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

using namespace perlin::jshader;

namespace {
    struct Formulas {
        explicit Formulas(const std::vector<std::pair<std::string, std::string>>& properties) {
            problems = custom.Load(properties);
            table.SetCustom(&custom);
        }
        std::vector<float> Get(const std::string& name) const {
            float out[4] = {};
            int components = 0;
            if (!custom.Get(name, out, components))
                return {};
            return {out, out + components};
        }
        UniformTable table;
        CustomUniforms custom;
        std::vector<std::string> problems;
    };
}

TEST(CustomUniforms, ReadsEveryKindOfName) {
    FrameState frame;
    frame.frameTimeCounter = 2.5f;
    frame.modelView[6] = 7.0f;
    frame.cameraPosition[0] = 1.0;
    frame.cameraPosition[1] = 2.0;
    frame.cameraPosition[2] = 3.0;
    Formulas f({{"uniform.float.later", "part * 2"},
                {"uniform.float.part", "position.z + 1"},
                {"variable.vec3.position", "vec3(cameraPosition.x, cameraPosition.y, cameraPosition.b)"},
                {"uniform.vec3.whole", "cameraPosition"},
                {"uniform.float.element", "gbufferModelView.1.2"},
                {"uniform.float.outside", "gbufferModelView.4.0"},
                {"uniform.bool.words", "true && !false"},
                {"uniform.float.missing", "unknownName + 1"},
                {"uniform.int.whole_number", "frameTimeCounter"},
                {"uniform.float.broken", "max(1, 2"}});
    ASSERT_EQ(f.problems.size(), 1);
    EXPECT_TRUE(f.problems[0].contains("uniform.float.broken"));
    f.custom.Evaluate(frame, f.table);
    EXPECT_EQ(f.Get("later"), std::vector<float>{8.0f});
    EXPECT_EQ(f.Get("part"), std::vector<float>{4.0f});
    EXPECT_EQ(f.Get("position"), (std::vector<float>{1.0f, 2.0f, 3.0f}));
    EXPECT_EQ(f.Get("whole"), (std::vector<float>{1.0f, 2.0f, 3.0f}));
    EXPECT_EQ(f.Get("element"), std::vector<float>{7.0f});
    EXPECT_EQ(f.Get("outside"), std::vector<float>{0.0f});
    EXPECT_EQ(f.Get("words"), std::vector<float>{1.0f});
    EXPECT_EQ(f.Get("missing"), std::vector<float>{1.0f});
    EXPECT_EQ(f.Get("whole_number"), std::vector<float>{2.0f});
    EXPECT_TRUE(f.Get("broken").empty());
}

TEST(CustomUniforms, ReadsTheLargestTableEntries) {
    Formulas f(
        {{"uniform.float.matrix", "iris_TextureMat.3.3"}, {"uniform.float.lights", "perlinDynamicLights.x"}});
    FrameState frame;
    frame.dynamicLights[0][0] = 5.0f;
    f.custom.Evaluate(frame, f.table);
    EXPECT_EQ(f.Get("matrix"), std::vector<float>{1.0f});
    EXPECT_EQ(f.Get("lights"), std::vector<float>{5.0f});
}

TEST(CustomUniforms, EvaluatesFunctionsAndKeepsSmoothedValues) {
    Formulas f({{"uniform.float.choice", "if(worldTime > 100, 1, worldTime > 50, 2, 3)"},
                {"uniform.float.found", "in(worldTime, 10, 60, 90)"},
                {"uniform.float.least", "min(4, 2 + 1, max(7, 9))"},
                {"uniform.float.divided", "7 % 4 + 1 / 0"},
                {"uniform.float.smoothed", "smooth(1, worldTime, 2, 4)"}});
    FrameState frame;
    frame.worldTime = 60;
    frame.frameTime = 0.5f;
    f.custom.Evaluate(frame, f.table);
    EXPECT_EQ(f.Get("choice"), std::vector<float>{2.0f});
    EXPECT_EQ(f.Get("found"), std::vector<float>{1.0f});
    EXPECT_EQ(f.Get("least"), std::vector<float>{3.0f});
    EXPECT_EQ(f.Get("divided"), std::vector<float>{3.0f});
    EXPECT_EQ(f.Get("smoothed"), std::vector<float>{60.0f});
    frame.worldTime = 160;
    f.custom.Evaluate(frame, f.table);
    EXPECT_FLOAT_EQ(f.Get("smoothed").at(0), static_cast<float>(60.0 + 100.0 * (1.0 - std::exp(-0.25))));
}
