#include "client/systems/javashaders/ProgramSet.hpp"
#include "client/systems/javashaders/PipelineConfig.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace perlin::jshader;
namespace {
    class MemoryPack final : public PackSource {
    public:
        std::map<std::string, std::string> files;
        mutable std::map<std::string, int> reads;
        bool Exists(const std::string& path) const override {
            return files.contains(path);
        }
        bool Read(const std::string& path, std::string& out) const override {
            const auto it = files.find(path);
            if (it == files.end())
                return false;
            out = it->second;
            reads[path]++;
            return true;
        }
        std::vector<std::string> List(const std::string& dir) const override {
            std::vector<std::string> out;
            for (const auto& [path, data] : files)
                if (dir.empty() || path.starts_with(dir + "/"))
                    out.push_back(path);
            return out;
        }
        std::string Name() const override {
            return "fixture";
        }
    };
}

TEST(JavaShaderCapability, PicksProgramsByFeatureAndOption) {
    auto pack = std::make_shared<MemoryPack>();
    pack->files = {
        {"shaders.properties",
         "iris.features.required=COMPUTE_SHADERS\n"
         "iris.features.optional=CUSTOM_IMAGES\n"
         "RT_STEPS.values=8 16 32\ncolortex4Format=RGBA16F\nclear.colortex4=false\n"
         "shadowDistance=128\nshadowHardwareFiltering=true\n"
         "sliders=RT_STEPS EXPOSURE\nEXPOSURE=1.0\nEXPOSURE.min=0.2\nEXPOSURE.max=3.0\n"},
        {"setup_b.csh", "#version 430\n#ifndef RT_STEPS\n#define RT_STEPS 16\n#endif\nvoid main() {}\n"},
        {"composite2_a.csh", "#version 430\nvoid main() {}\n"},
        {"world0/composite2_a.csh", "#version 430\n// dimension\nvoid main() {}\n"},
        {"gbuffers_terrain.tcs", "#version 430\nvoid main() {}\n"},
        {"gbuffers_terrain.tes", "#version 430\nvoid main() {}\n"},
        {"gbuffers_water.tcs", "#include \"missing.glsl\"\n"},
        {"final.fsh", "#version 330\n#define EXPOSURE 1.0\n"
                      "const bool colortex2MipmapEnabled = false;\nvoid main() {}\n"},
        {"deferred.fsh",
         "#version 330\nconst bool colortex2MipmapEnabled = true;\nconst bool gaux1MipmapEnabled = true;\nvoid main() {}\n"}};
    const MacroMap caps{{"IRIS_FEATURE_COMPUTE_SHADERS", ""},
                        {"IRIS_FEATURE_CUSTOM_IMAGES", ""},
                        {"IRIS_FEATURE_ENTITY_TRANSLUCENT", ""}};
    ShaderPackInstance instance(pack, {{"RT_STEPS", "32"}}, caps);
    EXPECT_TRUE(instance.MissingFeatures().empty());
    EXPECT_TRUE(instance.ActiveFeatures().contains("COMPUTE_SHADERS"));
    EXPECT_TRUE(instance.ActiveFeatures().contains("CUSTOM_IMAGES"));
    EXPECT_FALSE(instance.EngineMacros().contains("IRIS_FEATURE_ENTITY_TRANSLUCENT"));
    EXPECT_EQ(instance.Macros().at("RT_STEPS"), "32");
    EXPECT_TRUE(std::ranges::any_of(instance.Options(), [](const ShaderOption& opt) {
        return opt.name == "RT_STEPS" && opt.values.size() == 3 && opt.defaultValue == "16";
    }));
    EXPECT_EQ(instance.PassChain("setup"), std::vector<std::string>{"setup"});
    auto setup = instance.Program("setup");
    EXPECT_TRUE(setup->found);
    ASSERT_EQ(setup->compute.size(), 1);
    EXPECT_TRUE(setup->compute[0].ok);
    EXPECT_TRUE(setup->compute[0].text.contains("#define RT_STEPS 32"));
    EXPECT_TRUE(instance.ProgramExists("gbuffers_terrain"));
    EXPECT_TRUE(instance.Program("gbuffers_terrain")->HasTessellation());
    EXPECT_TRUE(instance.Program("gbuffers_terrain")->tessControl.ok);
    EXPECT_TRUE(instance.Program("gbuffers_water")->HasTessellation());
    EXPECT_FALSE(instance.Program("gbuffers_water")->tessControl.ok);
    EXPECT_EQ(ColorBufferIndex("colortex15"), 15);
    EXPECT_EQ(ColorBufferIndex("gaux4"), 7);
    EXPECT_EQ(ColorBufferIndex("gnormal"), 2);
    EXPECT_EQ(ColorBufferIndex("composite"), 3);
    EXPECT_EQ(ColorBufferIndex("colortex16"), -1);
    EXPECT_EQ(ColorBufferIndex("colortex"), -1);
    auto config = ParsePipelineConfig(instance);
    EXPECT_EQ(config.color[4].format, BufferFormat::RGBA16F);
    EXPECT_FALSE(config.color[4].clear);
    EXPECT_TRUE(config.color[2].mipmap);
    EXPECT_TRUE(config.color[4].mipmap);
    EXPECT_EQ(config.shadowDistance, 128);
    EXPECT_TRUE(config.shadowHardwareFiltering[0]);
    EXPECT_TRUE(config.shadowHardwareFiltering[1]);
    const auto sky = instance.Program("gbuffers_skybasic");
    EXPECT_TRUE(sky->found);
    EXPECT_EQ(sky->sourceName, "builtin_fixed_function");
    EXPECT_TRUE(sky->fragment.text.contains("gl_FragData[0]"));
    EXPECT_FALSE(sky->fragment.text.contains("sampler2D"));
    const auto hand = instance.Program("gbuffers_hand");
    EXPECT_TRUE(hand->found);
    EXPECT_TRUE(hand->fragment.text.contains("texture2D(gtexture"));
    EXPECT_EQ(hand->drawBuffers, std::vector<int>{0});
    EXPECT_FALSE(instance.Program("composite99")->found);
    EXPECT_FALSE(instance.Program("shadow")->found);
    EXPECT_EQ(instance.Program("gbuffers_terrain")->sourceName, "gbuffers_terrain");
    EXPECT_TRUE(instance.Program("deferred")->colorMips[2]);
    EXPECT_TRUE(instance.Program("deferred")->colorMips[4]);
    EXPECT_FALSE(instance.Program("final")->colorMips[2]);
    pack->files["world1/composite.fsh"] = "#incude \"/settings.glsl\"\nvoid main() {}\n";
    pack->files["Settings.glsl"] = "// shader settings\n";
    instance.Reload({});
    instance.SetDimension("world1");
    EXPECT_TRUE(instance.Program("composite")->fragment.ok);
    EXPECT_TRUE(instance.Program("composite")->fragment.text.contains("// shader settings"));
    instance.SetDimension("world0");
    EXPECT_EQ(instance.PassChain("composite"), std::vector<std::string>{"composite2"});
    EXPECT_TRUE(instance.Program("composite2")->compute[0].text.contains("// dimension"));
    instance.Reload({{"RT_STEPS", "not-a-choice"}});
    EXPECT_EQ(instance.Macros().at("RT_STEPS"), "16");
    EXPECT_TRUE(instance.Program("setup")->compute[0].text.contains("#define RT_STEPS 16"));
    EXPECT_TRUE(std::ranges::any_of(instance.Options(), [](const ShaderOption& opt) {
        return opt.name == "EXPOSURE" && opt.values.size() > 2 && opt.values.front() == "0.2" &&
               opt.values.back() == "3.0" && std::ranges::find(opt.values, "1.0") != opt.values.end();
    }));
    instance.Reload({{"EXPOSURE", "0.62"}});
    EXPECT_EQ(instance.Macros().at("EXPOSURE"), "0.62");
    EXPECT_TRUE(instance.Program("final")->fragment.text.contains("#define EXPOSURE 0.62"));
    instance.Reload({{"EXPOSURE", "-1.0"}});
    EXPECT_EQ(instance.Macros().at("EXPOSURE"), "1.0");
    EXPECT_TRUE(instance.Program("final")->fragment.text.contains("#define EXPOSURE 1.0"));
    pack->files["shaders.properties"] += "iris.features.required=COMPUTE_SHADERS TESSELLATION_SHADERS\n";
    instance.Reload({});
    EXPECT_EQ(instance.MissingFeatures(), std::vector<std::string>{"TESSELLATION_SHADERS"});
    EXPECT_FALSE(instance.FirstError().empty());
}

TEST(JavaShaderCapability, ReadsEachFileOnceForAllPrograms) {
    auto pack = std::make_shared<MemoryPack>();
    pack->files = {
        {"lib/common.glsl", "#define QUALITY 2 //[1 2 3]\nconst float shadowDistance = 64.0 * QUALITY;\n"},
        {"lib/loop.glsl", "#include \"/lib/loop.glsl\"\n"},
        {"gbuffers_basic.fsh", "#include \"/lib/common.glsl\"\n/* DRAWBUFFERS:03 */\n"
                               "const bool colortex3MipmapEnabled = true;\nvoid main() {}"},
        {"gbuffers_basic.vsh", "#include \"/lib/common.glsl\"\r\nvoid main() {}\r\n"},
        {"composite.fsh", "  # include </lib/common.glsl>\nvoid main() {}\n"},
        {"final.fsh", "#include \"lib/loop.glsl\"\n"}};
    ShaderPackInstance instance(pack, {{"QUALITY", "3"}}, {});
    pack->reads.clear();
    EXPECT_EQ(instance.GetDirectives().Number("shadowDistance", 0.0), 192.0);
    const auto basic = instance.Program("gbuffers_basic"), line = instance.Program("gbuffers_line");
    for (const auto& [path, count] : pack->reads)
        EXPECT_EQ(count, 1) << path;
    EXPECT_EQ(basic->vertex.text,
              "#define QUALITY 3 //[1 2 3]\nconst float shadowDistance = 64.0 * QUALITY;\n"
              "void main() {}\n");
    EXPECT_EQ(basic->drawBuffers, (std::vector<int>{0, 3}));
    EXPECT_TRUE(basic->colorMips[3]);
    EXPECT_EQ(line->name, "gbuffers_line");
    EXPECT_EQ(line->sourceName, "gbuffers_basic");
    EXPECT_EQ(line->fragment.text, basic->fragment.text);
    EXPECT_EQ(line->drawBuffers, basic->drawBuffers);
    EXPECT_FALSE(line->colorMips[3]);
    EXPECT_EQ(instance.Program("final")->fragment.error, "include depth exceeded at lib/loop.glsl:1");
}

TEST(JavaShaderCapability, UnfinishedConditionsAreZero) {
    EXPECT_EQ(EvalCondition("", {}), 0);
    EXPECT_EQ(EvalCondition("1 ==", {}), 0);
    MacroMap macros;
    EXPECT_EQ(ResolveConditionals("#if // nothing\na\n#else\nb\n#endif\n", macros), "\n\n\nb\n\n");
}
