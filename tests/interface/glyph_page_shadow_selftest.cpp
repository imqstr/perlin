// A private-use glyph (a resource pack icon) is drawn in its own colours, so the text colour must not tint it.
// Its shadow and outline still have to be dark: a shadow drawn at full brightness shows as a second white copy of
// the icon one pixel down and to the right.
#include "client/systems/text/McFont.hpp"
#include "client/ui/draw/Text.hpp"

#include <gtest/gtest.h>
#include <cstdint>
#include <string>
#include <vector>

namespace {
    struct Capture : perlin::ui::draw::TextSink {
        struct Drawn {
            float x, y;
            uint32_t color;
        };
        std::vector<Drawn> quads;
        int Device() const override {
            return 1;
        }
        uint32_t Texture(const std::string&) override {
            return 1;
        }
        void Quad(uint32_t, float x, float y, float, float, float, float, float, float,
                  uint32_t color) override {
            quads.push_back({x, y, color});
        }
        void Skewed(uint32_t, const float xy[8], const float[8], uint32_t color) override {
            quads.push_back({xy[0], xy[1], color});
        }
    };

    uint32_t Channel(uint32_t packed, int shift) {
        return (packed >> shift) & 0xFF;
    }

    bool Gray(uint32_t packed, uint32_t level) {
        return Channel(packed, 0) == level && Channel(packed, 8) == level && Channel(packed, 16) == level;
    }
}

using namespace perlin::ui;

class GlyphPageShadowTest : public testing::Test {
protected:
    GlyphPageShadowTest() {
        font.UseBuiltin();
        page[pixel] = page[pixel + 1] = page[pixel + 2] = page[pixel + 3] = 255;
        font.AddGlyphPage(0xf8, page, 256, 256);
    }
    McFont& font = McFont::Instance();
    std::vector<uint8_t> page = std::vector<uint8_t>(256 * 256 * 4, 0);
    const size_t pixel = (static_cast<size_t>(8) * 256 + 8) * 4;
    const std::string icon = "\xef\xa0\x80"; // U+F800
};

TEST_F(GlyphPageShadowTest, ShadowIsAQuarterAsBright) {
    using namespace perlin::ui;

    draw::Face face;
    face.shadow = true;
    Capture shadowed;
    draw::EmitText(face, icon, 0, 7, draw::Color{255, 255, 255, 255}, shadowed);
    ASSERT_EQ(shadowed.quads.size(), 2) << "expected a shadow quad and a main quad";
    const auto& shadow = shadowed.quads[0];
    const auto& main = shadowed.quads[1];
    EXPECT_TRUE(Gray(main.color, 255)) << "the icon itself is not drawn in its own colours";
    EXPECT_EQ(Channel(main.color, 24), 255);
    EXPECT_TRUE(Gray(shadow.color, 255 / 4)) << "the icon's shadow is not a quarter as bright as the icon";
    EXPECT_EQ(Channel(shadow.color, 24), 255);
    EXPECT_GT(shadow.x, main.x) << "the shadow is not below and to the right of the icon";
    EXPECT_GT(shadow.y, main.y);
}

TEST_F(GlyphPageShadowTest, OutlineIsBlack) {
    using namespace perlin::ui;

    draw::Face face;

    face.shadow = false;
    face.outline = true;
    Capture outlined;
    draw::EmitText(face, icon, 0, 7, draw::Color{255, 0, 0, 255}, outlined);
    ASSERT_EQ(outlined.quads.size(), 5) << "expected four outline quads and a main quad";
    for (size_t i = 0; i < 4; i++)
        ASSERT_TRUE(Gray(outlined.quads[i].color, 0)) << "an outline pass of the icon is not black";
    EXPECT_TRUE(Gray(outlined.quads[4].color, 255)) << "a red text colour tinted the icon";
}

TEST_F(GlyphPageShadowTest, EveryGlyphIsInTheTextureBeforeItIsDrawn) {
    struct Upload : Capture {
        const McFont& font = McFont::Instance();
        uint32_t uploaded = 0;
        uint32_t Texture(const std::string&) override {
            uploaded = font.Revision();
            return 1;
        }
    };
    font.AddGlyphPage(0, std::vector<uint8_t>(256 * 256 * 4, 255), 256, 256);
    font.PreferUnicode(true);
    Upload sink;
    draw::EmitText({}, "Options", 0, 7, draw::Color{255, 255, 255, 255}, sink);
    EXPECT_EQ(sink.quads.size(), 7);
    EXPECT_EQ(sink.uploaded, font.Revision()) << "letters rasterized after the upload are blank";
    font.PreferUnicode(false);
    font.ClearGlyphPages();
}
