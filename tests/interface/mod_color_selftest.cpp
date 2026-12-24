#include "client/ui/draw/Color.hpp"
#include "client/ui/Scene.hpp"

#include <gtest/gtest.h>

using namespace perlin::ui;
using namespace perlin::ui::draw;

TEST(ModColor, HexRoundTrip) {
    Color c;
    for (unsigned a = 0; a <= 255; ++a) {
        const uint32_t packed = 0x249be100u | a;
        EXPECT_TRUE(ParseColor(HexRgba(packed), c));
        EXPECT_EQ(c, (Color{36, 155, 225, static_cast<uint8_t>(a)}));
        EXPECT_TRUE(ParseColor("rgba(36, 155, 225," + std::to_string(a) + ")", c));
        EXPECT_EQ(c, (Color{36, 155, 225, static_cast<uint8_t>(a)}));
    }
    EXPECT_EQ(HexRgba(0xabcdef12), "#abcdef12");
    EXPECT_TRUE(ParseColor("rgb(255,0,128)", c));
    EXPECT_EQ(c, (Color{255, 0, 128, 255}));
    EXPECT_TRUE(ParseColor("#F03A", c));
    EXPECT_EQ(c, (Color{255, 0, 51, 170}));
    for (auto bad : {"rgba(1,2,3)", "rgba(1,2,3,256)", "rgba(-1,2,3,4)", "rgba(1,2,3,4,5)",
                     "rgba(1,2,3,4) trailing", "rgb(1,,3)", "#z00123"})
        EXPECT_FALSE(ParseColor(bad, c));
    EXPECT_EQ(PackPremultiplied(Color{255, 128, 0, 128}), 0x80004080u);
}

TEST(ModColor, FormatRunsKeepTheirAlpha) {
    Color c;
    auto runs = ParseFormatRuns("normal \xc2\xa7"
                                "c red",
                                HexRgba(0x249be180), 128.0f / 255.0f);
    ASSERT_EQ(runs.size(), 2);
    EXPECT_TRUE(ParseColor(runs[0].color, c));
    EXPECT_EQ(c, (Color{36, 155, 225, 128}));
    EXPECT_TRUE(ParseColor(runs[1].color, c));
    EXPECT_EQ(c.a, 128);
    EXPECT_EQ(c.r, 255);
}
