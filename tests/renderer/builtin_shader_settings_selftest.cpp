#include "client/systems/resources/ShaderSettings.hpp"
#include "client/systems/resources/BundledShaderPack.hpp"
#include "client/systems/renderer/SoftwareRayVolume.hpp"
#include <gtest/gtest.h>
#include <array>
#include <set>

using namespace perlin;

TEST(BuiltinShaderSettings, DefaultsAndSlots) {
    const auto vv = ParseShaderSettings(BundledShaderMeta());
    const auto rt = ParseShaderSettings(BundledPathTracingMeta());
    EXPECT_EQ(vv.size(), 35);
    EXPECT_EQ(rt.size(), 12);
    std::array<double, 36> defaults{};
    std::set<std::string> ids;
    std::set<int> slots;
    for (const auto& s : vv) {
        EXPECT_GE(s.slot, 0);
        EXPECT_LT(s.slot, 35);
        EXPECT_TRUE(slots.insert(s.slot).second);
        EXPECT_TRUE(ids.insert(s.id).second);
        defaults[s.slot] = s.def;
    }
    EXPECT_EQ(defaults[1], 1.05);
    EXPECT_EQ(defaults[14], 0.9);
    EXPECT_EQ(defaults[32], 0);
    EXPECT_EQ(defaults[33], 0.8);
    EXPECT_EQ(defaults[34], 1);
    slots.clear();
    defaults.fill(0.0);
    for (const auto& s : rt) {
        EXPECT_GE(s.slot, 0);
        EXPECT_LT(s.slot, 36);
        EXPECT_TRUE(slots.insert(s.slot).second);
        EXPECT_FALSE(ids.contains(s.id));
        defaults[s.slot] = s.def;
    }
    EXPECT_EQ(defaults[12], 0);
    EXPECT_EQ(defaults[32], 1);
    EXPECT_EQ(defaults[33], 0.8);
    EXPECT_EQ(defaults[34], 1);
    EXPECT_EQ(defaults[35], 3);
    EXPECT_EQ(defaults[19], 1.5);
}

TEST(BuiltinShaderSettings, PathTracingPresets) {
    json::Value root;
    std::string error;
    EXPECT_TRUE(json::Value::Parse(BundledPathTracingMeta(), root, error));
    const auto* presets = root.Find("presets");
    ASSERT_TRUE(presets);
    ASSERT_EQ(presets->ArrayOrEmpty().size(), 3);
    const int expected[] = {0, 3, 2};
    for (size_t i = 0; i < 3; ++i) {
        const auto* settings = presets->ArrayOrEmpty()[i].Find("settings");
        ASSERT_TRUE(settings);
        EXPECT_TRUE(settings->Find("rtRayBudget"));
        EXPECT_FALSE(settings->Find("rtShadowFilter"));
        EXPECT_EQ(settings->Find("rtRayBudget")->NumberOr(-1), expected[i]);
    }
}

TEST(BuiltinShaderSettings, RayVolumeLayout) {
    using namespace rayvolume;
    EXPECT_EQ(kTextureHeight, 904);
    EXPECT_EQ(kBytes, 1851392);
    EXPECT_EQ(MaterialIndex(0), kVolumeCells);
    EXPECT_EQ(MaterialIndex(65535) + 3, kLightStart);
    EXPECT_EQ(kLightStart + kLights, kPixels);
    for (unsigned i = 0; i < 65536; ++i) {
        const auto encoded = Encode(CellKind::Solid, i, 15);
        EXPECT_EQ(unsigned(encoded[0]) + unsigned(encoded[1]) * 256u, i);
        EXPECT_LT(MaterialIndex(static_cast<uint16_t>(i)) + 2, kPixels);
    }
    EXPECT_EQ(Encode(CellKind::Transmissive)[3], 32);
}
