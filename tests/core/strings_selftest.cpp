#include "util/Strings.hpp"

#include <gtest/gtest.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using namespace perlin;

namespace {

    static_assert(str::TrimView("  \t a b \r\n") == "a b");
    static_assert(str::TrimView("   ").empty());
    static_assert(str::AsciiLower('Q') == 'q' && str::AsciiLower('q') == 'q' && str::AsciiLower('1') == '1');
    static_assert(str::StripNamespace("minecraft:stone") == "stone");
    static_assert(str::StripNamespace("custom:stone") == "custom:stone");
    static_assert(str::TrimRightView("0.500", "0") == "0.5");
    static_assert(str::ContainsAny("abc", {"x", "bc"}) && !str::ContainsAny("abc", {"x", "y"}));
}

TEST(Strings, CaseTrimAndReplace) {
    EXPECT_EQ(str::Lower("MiXeD 123 \xC3\x89"), "mixed 123 \xC3\x89") << "lower leaves non-ascii bytes alone";
    EXPECT_EQ(str::Upper("MiXeD 123"), "MIXED 123") << "upper";
    EXPECT_EQ(str::Trim("\t x y \n"), "x y") << "trim keeps inner whitespace";

    EXPECT_EQ(str::ReplaceAll("a-b-c", "-", "+"), "a+b+c");
    EXPECT_EQ(str::ReplaceAll("aaa", "a", "aa"), "aaaaaa") << "replacement text is not rescanned";
    EXPECT_EQ(str::ReplaceAll("abc", "", "x"), "abc") << "empty needle changes nothing";
    EXPECT_EQ(str::ReplaceAll("abc", "abc", ""), "") << "replace with nothing";
    EXPECT_EQ(str::ReplaceAll("none", "z", "y"), "none");
    EXPECT_EQ(str::ReplaceFirst("a-b-c", "-", "+"), "a+b-c");
    EXPECT_EQ(str::ReplaceFirst("abc", "z", "y"), "abc") << "replace first without a match";
}

TEST(Strings, SplitAndJoin) {
    EXPECT_EQ(str::Split("a,b,,c", ','), (std::vector<std::string>{"a", "b", "", "c"}))
        << "split keeps empty parts";
    EXPECT_EQ(str::Split("a,b,,c", ',', true), (std::vector<std::string>{"a", "b", "c"}))
        << "split skips empty parts";
    EXPECT_EQ(str::Split("", ','), std::vector<std::string>{""}) << "split of empty input is one empty part";
    EXPECT_EQ(str::Split("", ',', true), std::vector<std::string>{})
        << "skipping split of empty input is empty";
    EXPECT_EQ(str::Split(",", ','), (std::vector<std::string>{"", ""}))
        << "lone separator gives two empty parts";

    std::vector<std::string> seen;
    str::ForEachSplit("x;y", ';', [&](std::string_view part) {
        seen.emplace_back(part);
    });
    EXPECT_EQ(seen, (std::vector<std::string>{"x", "y"})) << "for-each split visits every part";

    EXPECT_EQ(str::Join(std::vector<std::string>{"a", "b", "c"}, ", "), "a, b, c");
    EXPECT_EQ(str::Join(std::vector<std::string>{}, ","), "") << "join of nothing";
    EXPECT_EQ(str::Join(std::vector<std::string_view>{"solo"}, ","), "solo") << "join of one view";

    EXPECT_EQ(str::Cat("n=", 7, " ", 1.5f > 1.0f, 'c', std::string_view(" tail")), "n=7 1c tail")
        << "cat mixes strings, integers, bool and char";
    EXPECT_EQ(str::Key("a", 2, 'c'), "a|2|c") << "key separates with a bar";
}

TEST(Strings, ParseNumbers) {
    int i = 0;
    EXPECT_TRUE(str::Parse(" 42 ", i)) << "parse trims";
    EXPECT_EQ(i, 42);
    EXPECT_FALSE(str::Parse("4 2", i)) << "parse rejects inner whitespace";
    EXPECT_FALSE(str::Parse("12x", i)) << "parse rejects trailing junk";
    EXPECT_FALSE(str::Parse("", i)) << "parse rejects empty input";
    unsigned char byteValue = 0;
    EXPECT_FALSE(str::Parse("300", byteValue)) << "parse rejects overflow";

    uint32_t hex = 0;
    EXPECT_TRUE(str::Parse("ff", hex, 16));
    EXPECT_EQ(hex, 255);
    EXPECT_FALSE(str::Parse("fg", hex, 16)) << "parse rejects a bad hex digit";

    EXPECT_EQ(str::ParseDouble("1.5"), 1.5);
    EXPECT_EQ(str::ParseDouble("  2"), 2.0) << "parse double skips leading space";
    EXPECT_FALSE(str::ParseDouble("1.5x")) << "parse double rejects trailing junk";
    EXPECT_EQ(str::ParseDouble("1.5x", false), 1.5) << "parse double prefix mode";
    EXPECT_FALSE(str::ParseDouble("")) << "parse double rejects empty input";
    EXPECT_FALSE(str::ParseDouble("abc", false)) << "parse double prefix mode still needs a number";
}
