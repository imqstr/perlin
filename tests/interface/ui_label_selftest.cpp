// Label text layout: spaces are kept the way Bedrock draws them, and default label widths leave the
// shadow pixel, so server scoreboard rows padded with a leading space sit centred in their boxes.
#include "client/ui/LabelText.hpp"

#include <gtest/gtest.h>
#include <string>

namespace {

    // Every glyph is 6 px wide and a space 4 px, like the Minecraft bitmap font for these strings.
    float Measure(const std::string& s) {
        float w = 0;
        for (char c : s)
            w += c == ' ' ? 4.0f : 6.0f;
        return w;
    }
}

TEST(UiLabel, KeepsLeadingAndDoubledSpaces) {
    using perlin::ui::LabelDefaultWidth;
    using perlin::ui::WrapLabelText;
    const auto lines = WrapLabelText(" Points: 0", 0, Measure);
    ASSERT_EQ(lines.size(), 1) << "a leading space is kept";
    EXPECT_EQ(lines[0], " Points: 0");
    EXPECT_EQ(Measure(lines[0]), 4 + 7 * 6 + 4 + 6) << "the kept line measures the leading space";

    const auto doubled = WrapLabelText("a  b", 0, Measure);
    ASSERT_EQ(doubled.size(), 1) << "a doubled space is kept";
    EXPECT_EQ(doubled[0], "a  b");
}

TEST(UiLabel, WrapsAtSpaces) {
    using perlin::ui::LabelDefaultWidth;
    using perlin::ui::WrapLabelText;

    const auto wrapped = WrapLabelText("aaa bbb", 20, Measure);
    ASSERT_EQ(wrapped.size(), 2) << "the space a wrap breaks on is dropped";
    EXPECT_EQ(wrapped[0], "aaa");
    EXPECT_EQ(wrapped[1], "bbb");

    const auto lead = WrapLabelText(" aaa bbb", 25, Measure);
    ASSERT_EQ(lead.size(), 2) << "a leading space survives wrapping";
    EXPECT_EQ(lead[0], " aaa");
    EXPECT_EQ(lead[1], "bbb");
}

TEST(UiLabel, KeepsTheSpacesOfEveryParagraph) {
    using perlin::ui::LabelDefaultWidth;
    using perlin::ui::WrapLabelText;

    const auto paras = WrapLabelText(" a\n b", 0, Measure);
    ASSERT_EQ(paras.size(), 2) << "each paragraph keeps its leading space";
    EXPECT_EQ(paras[0], " a");
    EXPECT_EQ(paras[1], " b");
}

TEST(UiLabel, DefaultWidth) {
    using perlin::ui::LabelDefaultWidth;

    // The client's label width is the sum of the glyph advances, the last one included, rounded up;
    // the drop shadow is drawn outside it.
    const float text = Measure(" Points: 0");
    EXPECT_EQ(LabelDefaultWidth(text, true), text) << "bitmap labels measure their advances";
    EXPECT_EQ(LabelDefaultWidth(text + 0.25f, false), text + 1) << "label widths round up";
    EXPECT_EQ(LabelDefaultWidth(0, true), 0) << "empty labels have no width";
    EXPECT_EQ(LabelDefaultWidth(text, false), text) << "vector-font labels have no shadow pixel";
    EXPECT_EQ(LabelDefaultWidth(0, true), 0) << "an empty label has no width";
}
