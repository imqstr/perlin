#include "../support/TempDirectory.hpp"
#include "util/Angles.hpp"
#include "util/FileIo.hpp"
#include "util/JsonText.hpp"
#include "util/JsonValue.hpp"
#include "util/Strings.hpp"
#include "util/TextMetrics.hpp"
#include "util/Utf8.hpp"

#include <gtest/gtest.h>
#include <cmath>
#include <limits>
#include <string>

using namespace perlin;

namespace {

    bool Near(float a, float b) {
        return std::fabs(a - b) < 1e-3f;
    }

    std::string Encode(char32_t cp) {
        std::string out;
        AppendUtf8(out, cp);
        return out;
    }

    static_assert(text::DefaultTextWidth("") == 0);
    static_assert(text::DefaultTextWidth("i") == 2);
    static_assert(text::DefaultTextWidth("l`") == 6);
    static_assert(text::DefaultTextWidth("It[] ") == 20);
    static_assert(text::DefaultTextWidth("fk<>{}()*\"") == 50);
    static_assert(text::DefaultTextWidth("@~") == 14);
    static_assert(text::DefaultTextWidth("a") == 6);
    static_assert(text::DefaultTextWidth("\xC3\xA9") == 6);
    static_assert(text::DefaultTextWidth("\xE2\x82\xAC") == 6);
    static_assert(str::StripAnyNamespace("minecraft:stone") == "stone");
    static_assert(str::StripAnyNamespace("custom:stone") == "stone");
    static_assert(str::StripAnyNamespace("stone") == "stone");
    static_assert(str::StripAnyNamespace("").empty());
    static_assert(str::StripAnyNamespace("a:b:c") == "b:c");

    TEST(Util, Utf8) {
        EXPECT_EQ(Encode(0), std::string(1, '\0')) << "utf8 nul";
        EXPECT_EQ(Encode(0x7F), "\x7F") << "utf8 0x7f";
        EXPECT_EQ(Encode(0x80), "\xC2\x80") << "utf8 0x80";
        EXPECT_EQ(Encode(0x7FF), "\xDF\xBF") << "utf8 0x7ff";
        EXPECT_EQ(Encode(0x800), "\xE0\xA0\x80") << "utf8 0x800";
        EXPECT_EQ(Encode(0xA7), "\xC2\xA7") << "utf8 section sign";
        EXPECT_EQ(Encode(0x20AC), "\xE2\x82\xAC") << "utf8 euro";
        EXPECT_EQ(Encode(0xFFFF), "\xEF\xBF\xBF") << "utf8 0xffff";
        EXPECT_EQ(Encode(0x10000), "\xF0\x90\x80\x80") << "utf8 0x10000";
        EXPECT_EQ(Encode(0x1F600), "\xF0\x9F\x98\x80") << "utf8 emoji";
        EXPECT_EQ(Encode(0x10FFFF), "\xF4\x8F\xBF\xBF") << "utf8 max";
        std::string all;
        for (char32_t cp : {0x24u, 0xA2u, 0x20ACu, 0x10348u})
            AppendUtf8(all, cp);
        EXPECT_EQ(all, "\x24\xC2\xA2\xE2\x82\xAC\xF0\x90\x8D\x88") << "utf8 append accumulates";
        EXPECT_TRUE(IsValidUtf8(all)) << "utf8 output is valid";
    }

    TEST(Util, Utf8Detection) {
        EXPECT_TRUE(IsValidUtf8("")) << "empty input";
        EXPECT_TRUE(IsValidUtf8(std::string("a\0b", 3))) << "embedded NUL";
        for (const char* malformed :
             {"\x80", "\xc2", "a\xe2\x82", "\xf0\x90\x80", "\xf8", "\xc2x", "\xe2\x82x", "\xf0\x90\x80x"})
            EXPECT_FALSE(IsValidUtf8(malformed)) << "missing or invalid continuation byte";

        // Encoding detection checks byte structure only, including for non-scalar values.
        for (const char* shaped : {"\xc0\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xf7\xbf\xbf\xbf"}) {
            EXPECT_TRUE(IsValidUtf8(shaped)) << "structurally complete sequence";
            EXPECT_EQ(EnsureUtf8(shaped), shaped) << "complete sequence bypasses legacy conversion";
        }
#ifndef _WIN32
        EXPECT_EQ(EnsureUtf8("\xc3\xa9\xff"), "\xc3\x83\xc2\xa9\xc3\xbf") << "fallback converts all bytes";
#endif
    }

    TEST(Util, JsonText) {
        EXPECT_TRUE(json::Escape("").empty());
        EXPECT_EQ(json::Quote(""), "\"\"") << "quote empty";
        EXPECT_EQ(json::Escape("plain"), "plain");
        EXPECT_EQ(json::Escape("a\"b\\c"), "a\\\"b\\\\c") << "escape quote backslash";
        EXPECT_EQ(json::Escape("\n\r\t"), "\\n\\r\\t") << "escape whitespace controls";
        EXPECT_EQ(json::Escape(std::string("\x01\x1f", 2)), "\\u0001\\u001f") << "escape low controls";
        EXPECT_EQ(json::Escape(std::string(1, '\0')), "\\u0000") << "escape nul";
        EXPECT_EQ(json::Escape("\x7F"), "\x7F") << "escape del untouched";
        EXPECT_EQ(json::Escape("\xC3\xA9\xE2\x82\xAC"), "\xC3\xA9\xE2\x82\xAC") << "escape keeps utf8";
        EXPECT_EQ(json::Quote("x\"y"), "\"x\\\"y\"") << "quote escapes";
        std::string appended = "k=";
        json::AppendEscaped(appended, "\"");
        EXPECT_EQ(appended, "k=\\\"") << "append escaped";
        std::string every;
        for (int c = 0; c < 0x20; c++)
            every += static_cast<char>(c);
        every += "\"\\end";
        json::Value parsed;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(json::Quote(every), parsed, error))
            << "quote round trips through the parser";
        EXPECT_TRUE(parsed.IsString());
        EXPECT_EQ(parsed.StringOrEmpty(), every);
    }

    TEST(Util, StripFormatting) {
        EXPECT_TRUE(str::StripFormatting("").empty());
        EXPECT_EQ(str::StripFormatting("plain"), "plain");
        EXPECT_EQ(str::StripFormatting("\xC2\xA7"
                                       "aHi"),
                  "Hi")
            << "strip code";
        EXPECT_EQ(str::StripFormatting("\xC2\xA7"
                                       "aHi \xC2\xA7r "),
                  "Hi  ")
            << "strip keeps surrounding space";
        EXPECT_TRUE(str::StripFormatting("\xC2\xA7"
                                         "a")
                        .empty())
            << "strip trailing code";
        EXPECT_TRUE(str::StripFormatting("\xC2\xA7").empty()) << "strip lone section sign";
        EXPECT_EQ(str::StripFormatting("\xC2").size(), 1) << "strip lone lead byte kept";
        EXPECT_EQ(str::StripFormatting("\xC2\xA7"
                                       "a\xC2\xA7"
                                       "bX"),
                  "X")
            << "strip consecutive codes";
        EXPECT_EQ(str::StripFormatting("\xE2\x80\xA7x"), "\xE2\x80\xA7x")
            << "strip leaves other 0xA7 continuation";
        EXPECT_EQ(str::StripFormatting("\xA7"
                                       "aX"),
                  "\xA7"
                  "aX")
            << "latin1 not stripped by default";
        EXPECT_EQ(str::StripFormatting("\xA7"
                                       "aX",
                                       str::SectionEncoding::Utf8OrLatin1),
                  "X")
            << "latin1 stripped on request";
        EXPECT_EQ(str::StripFormatting("\xC2\xA7"
                                       "bY",
                                       str::SectionEncoding::Utf8OrLatin1),
                  "Y")
            << "utf8 stripped in latin1 mode";
        EXPECT_EQ(str::Trim(str::StripFormatting("\xC2\xA7"
                                                 "aHi \xC2\xA7r ")),
                  "Hi")
            << "strip then trim";
    }

    TEST(Util, TextMetrics) {
        EXPECT_EQ(text::DefaultTextWidth("Hello"), 6 + 6 + 3 + 3 + 6);
        EXPECT_EQ(text::DefaultTextWidth("Zoom -"), 6 * 3 + 6 + 4 + 6);
        EXPECT_EQ(text::DefaultTextWidth("\xC2\xA7"), 6) << "width section sign is one glyph";
        const std::string wide = Encode(0x1F600);
        EXPECT_EQ(text::DefaultTextWidth(wide), 6) << "width counts one glyph for four bytes";
    }

    TEST(Util, Angles) {
        EXPECT_NEAR(math::WrapDegrees(0), 0, 1e-3f) << "wrap zero";
        EXPECT_NEAR(math::WrapDegrees(90), 90, 1e-3f);
        EXPECT_NEAR(math::WrapDegrees(-90), -90, 1e-3f);
        EXPECT_NEAR(math::WrapDegrees(180), -180, 1e-3f);
        EXPECT_NEAR(math::WrapDegrees(-180), -180, 1e-3f);
        EXPECT_NEAR(math::WrapDegrees(181), -179, 1e-3f);
        EXPECT_NEAR(math::WrapDegrees(-181), 179, 1e-3f);
        EXPECT_NEAR(math::WrapDegrees(540), -180, 1e-3f);
        EXPECT_NEAR(math::WrapDegrees(-540), -180, 1e-3f);
        EXPECT_NEAR(math::WrapDegrees(720), 0, 1e-3f);
        EXPECT_NEAR(math::WrapDegrees(3600 + 45), 45, 1e-3f) << "wrap large";
        EXPECT_TRUE(std::isnan(math::WrapDegrees(std::numeric_limits<float>::quiet_NaN()))) << "wrap nan";
        EXPECT_TRUE(std::isnan(math::WrapDegrees(std::numeric_limits<float>::infinity()))) << "wrap inf";
        for (float a = -1000.0f; a < 1000.0f; a += 7.3f) {
            const float w = math::WrapDegrees(a);
            EXPECT_GE(w, -180.0f) << "wrap range";
            EXPECT_LT(w, 180.0f);
            EXPECT_TRUE(Near(std::remainder(a - w, 360.0f), 0.0f) ||
                        std::fabs(std::remainder(a - w, 360.0f)) < 0.05f)
                << "wrap congruent";
        }
    }

    TEST(Util, FileRead) {
        const test::TempDirectory temporary;
        const auto& dir = temporary.Path();
        const auto path = dir / "a.txt";
        std::string text = "keep";
        EXPECT_FALSE(file::Read(dir / "missing.txt", text)) << "read missing reports failure";
        EXPECT_TRUE(file::Read(dir / "missing.txt").empty()) << "read missing text is empty";
        EXPECT_TRUE(file::Write(path, std::string("a\r\nb\0c", 6)));
        std::string out;
        EXPECT_TRUE(file::Read(path, out)) << "read is binary exact";
        EXPECT_EQ(out, std::string("a\r\nb\0c", 6));
        EXPECT_TRUE(file::Write(dir / "empty.txt", ""));
        EXPECT_TRUE(file::Read(dir / "empty.txt", out));
        EXPECT_TRUE(out.empty());
        EXPECT_FALSE(file::Read(dir, out)) << "read directory fails";
    }
}
