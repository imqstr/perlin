#include "client/ui/Crosshair.hpp"

#include "client/systems/resources/TextureLoader.hpp"

#include <gtest/gtest.h>

TEST(Crosshair, JavaCrosshairBounds) {
    using perlin::ui::CrosshairRect;
    const auto standard = CrosshairRect(160.0f, 120.0f, 1);
    const auto scaled = CrosshairRect(160.0f, 120.0f, 3);
    const auto odd = CrosshairRect(160.5f, 120.5f, 2);
    const auto shifted = CrosshairRect(158.75f, 124.25f, 1);
    EXPECT_EQ(standard.x, 152) << "Unexpected Java crosshair bounds";
    EXPECT_EQ(standard.y, 112);
    EXPECT_EQ(standard.size, 15);
    EXPECT_EQ(scaled.x, 456);
    EXPECT_EQ(scaled.y, 336);
    EXPECT_EQ(scaled.size, 45);
    EXPECT_EQ(odd.x, 306);
    EXPECT_EQ(odd.y, 226);
    EXPECT_EQ(odd.size, 30);
    EXPECT_EQ(shifted.x, 151);
    EXPECT_EQ(shifted.y, 116);
    EXPECT_EQ(shifted.size, 15);
}

TEST(Crosshair, JavaAttackIndicatorLayers) {
    using perlin::ui::CrosshairRect;
    using namespace perlin::ui;
    const auto hidden = BuildCursorLayers(306, 226, 30, 30, -1, 304, 258);
    const auto empty = BuildCursorLayers(306, 226, 30, 30, 0, 304, 258);
    const auto partial = BuildCursorLayers(306, 226, 30, 30, AttackIndicator(0.6f, false, false), 304, 258);
    const auto ready = BuildCursorLayers(306, 226, 30, 30, AttackIndicator(1.f, true, true), 304, 258);
    EXPECT_EQ(hidden.count, 1) << "Unexpected Java attack indicator bounds or state";
    EXPECT_EQ(empty.count, 2);
    EXPECT_EQ(partial.count, 3);
    EXPECT_EQ(partial.quads[1].y, 258);
    EXPECT_EQ(partial.quads[2].w, 20);
    EXPECT_EQ(partial.quads[2].u, 0.625f);
    EXPECT_EQ(partial.quads[2].h, 8);
    EXPECT_EQ(ready.count, 2);
    EXPECT_EQ(ready.quads[1].h, 32);
    EXPECT_EQ(AttackIndicator(1.f, true, false), -1);
    EXPECT_EQ(AttackIndicator(1.f, false, true), -1);
    EXPECT_EQ(AttackIndicator(0.99f, true, true), 16);
}

TEST(Crosshair, JavaCursorAtlas) {
    using perlin::ui::CrosshairRect;
    using namespace perlin::ui;

    const auto atlas = CursorAtlas({}, {}, {}, {}, {});
    const perlin::Texture custom{1, 1, {12, 34, 56, 255}};
    const auto overridden = CursorAtlas(custom, {}, custom, {}, {});
    EXPECT_EQ(atlas.width, 16) << "Unexpected Java cursor sprite pixels";
    EXPECT_EQ(atlas.height, 56);
    EXPECT_EQ(atlas.pixels[16 * 16 * 4 + 3], 0);
    EXPECT_EQ(atlas.pixels[(17 * 16 + 4) * 4 + 3], 255);
    EXPECT_EQ(atlas.pixels[(22 * 16 + 5) * 4 + 3], 255);
    EXPECT_EQ(overridden.pixels[0], 12);
    EXPECT_EQ(overridden.pixels[20 * 16 * 4 + 1], 34);
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            const bool on = (x == 7 && y >= 3 && y <= 11) || (y == 7 && x >= 3 && x <= 11);
            ASSERT_EQ(atlas.pixels[(y * 16 + x) * 4 + 3], (on ? 255 : 0));
        }
    }
}

TEST(Crosshair, BedrockCursorLayers) {
    using perlin::ui::CrosshairRect;
    using namespace perlin::ui;
    const auto ready = BuildCursorLayers(306, 226, 30, 30, AttackIndicator(1.f, true, true), 304, 258);
    const auto bedrock = BedrockCursorLayers(160.5f, 120.5f, 2);
    const auto shiftedBedrock = BedrockCursorLayers(158.75f, 124.25f, 3);
    const auto& q = bedrock.quads[0];
    EXPECT_EQ(bedrock.count, 1) << "Bedrock cursor or Java attack sprite bounds changed";
    EXPECT_EQ(q.x, 304);
    EXPECT_EQ(q.y, 224);
    EXPECT_EQ(q.w, 32);
    EXPECT_EQ(q.h, 32);
    EXPECT_EQ(q.u, 1.f);
    EXPECT_EQ(q.top, 40.f / 56);
    EXPECT_EQ(q.bottom, 1.f);
    EXPECT_EQ(shiftedBedrock.quads[0].x, 450);
    EXPECT_EQ(shiftedBedrock.quads[0].y, 348);
    EXPECT_EQ(shiftedBedrock.quads[0].w, 48);
    EXPECT_EQ(ready.quads[1].bottom, q.top);
}

TEST(Crosshair, BedrockIconCrop) {
    using perlin::ui::CrosshairRect;
    using namespace perlin::ui;
    const perlin::Texture custom{1, 1, {12, 34, 56, 255}};
    perlin::Texture icons{512, 512, {}};
    icons.pixels.resize(512 * 512 * 4);
    icons.pixels[(31 * 512 + 31) * 4] = 123;
    icons.pixels[(31 * 512 + 31) * 4 + 3] = 255;
    const auto tile = BedrockCursorFromIcons(icons);
    const auto both = CursorAtlas(custom, {}, {}, {}, tile);
    EXPECT_EQ(tile.width, 32) << "Bedrock icon crop must preserve the last texel and keep Java separate";
    EXPECT_EQ(tile.height, 32);
    EXPECT_EQ(both.width, 32);
    EXPECT_EQ(both.height, 112);
    EXPECT_EQ(both.pixels[0], 12);
    EXPECT_EQ(both.pixels[both.pixels.size() - 4], 123);
    EXPECT_EQ(both.pixels.back(), 255);
    EXPECT_EQ(BedrockCursorFromIcons({512, 1, {}}).width, 0);
}

TEST(Crosshair, AttackIndicatorBounds) {
    using perlin::ui::CrosshairRect;
    using namespace perlin::ui;
    const auto hidden = BuildCursorLayers(306, 226, 30, 30, -1, 304, 258);
    const auto indicator = AttackIndicatorRect(160.5f, 120.5f, 2);
    EXPECT_EQ(indicator.x, 304);
    EXPECT_EQ(indicator.y, 258);
    EXPECT_EQ(indicator.size, 32);
    EXPECT_EQ(hidden.quads[0].u, 15.f / 16);
    EXPECT_EQ(hidden.quads[0].bottom, 15.f / 56);
}
