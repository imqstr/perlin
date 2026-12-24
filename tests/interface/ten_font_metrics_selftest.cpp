#include "client/ui/TenFont.hpp"
#include "client/systems/text/McFont.hpp"
#include <gtest/gtest.h>
#include <bit>
#include <cmath>
#include <fstream>
#include <iterator>

TEST(TenFontMetrics, MatchTheInstalledFont) {
    auto& font = perlin::ui::TenFont::Instance();
    font.EnsureLoaded();
    if (!font.Available())
        GTEST_SKIP();
    std::ifstream input(font.Path(), std::ios::binary);
    const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(input), {}};
    const auto u16 = [&](size_t at) {
        return uint16_t((uint16_t(bytes.at(at)) << 8) | bytes.at(at + 1));
    };
    const auto u32 = [&](size_t at) {
        return (uint32_t(u16(at)) << 16) | u16(at + 2);
    };
    size_t head = 0, hhea = 0;
    for (size_t i = 0; i < u16(4); ++i) {
        const size_t record = 12 + i * 16;
        const std::string tag(bytes.begin() + record, bytes.begin() + record + 4);
        if (tag == "head")
            head = u32(record + 8);
        if (tag == "hhea")
            hhea = u32(record + 8);
    }
    EXPECT_TRUE(head);
    EXPECT_TRUE(hhea);
    EXPECT_TRUE(u16(head + 18));
    const float units = u16(head + 18);
    const float ascent = std::bit_cast<int16_t>(u16(hhea + 4));
    const float descent = -std::bit_cast<int16_t>(u16(hhea + 6));
    for (float scale : {0.5f, 0.75f, 1.0f, 1.5f, 2.0f}) {
        const float em = font.Em(scale);
        const float fallbackAdvance = perlin::ui::McFont::Instance().Get(0xe000).advance * em / 8.0f;
        ASSERT_NEAR(font.Advance(0xe000, scale), fallbackAdvance, 1e-5f);
        ASSERT_NEAR(font.Ascent(scale), ascent * em / units, 1e-5f)
            << "font metrics differ from the installed font tables";
        ASSERT_NEAR(font.Descent(scale), descent * em / units, 1e-5f);
        ASSERT_GT(font.XHeight(scale), 0);
    }
}
