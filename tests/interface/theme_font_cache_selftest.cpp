#include "client/systems/resources/ThemeFontCache.hpp"
#include "network/http/Http.hpp"
#include "util/FileIo.hpp"
#include "../support/TempDirectory.hpp"
#include <gtest/gtest.h>
#include <map>
#include <vector>

using namespace perlin;
using namespace perlin::ui;
namespace fs = std::filesystem;
namespace {
    std::map<std::string, http::Response> replies;
    std::vector<std::string> requested;
    void U16(std::string& data, size_t at, unsigned v) {
        data[at] = char(v >> 8);
        data[at + 1] = char(v);
    }
    void U32(std::string& data, size_t at, unsigned v) {
        U16(data, at, v >> 16);
        U16(data, at + 2, v);
    }
    // A synthetic sfnt directory and minimal metadata for testing transport/cache checks,
    // not a rasterizable font and not a redistributed Mojang asset.
    std::string Fixture() {
        constexpr std::array<std::string_view, 7> tags = {"cmap", "head", "hhea", "hmtx",
                                                          "maxp", "loca", "glyf"};
        constexpr std::array<size_t, 7> lengths = {16, 54, 36, 4, 6, 4, 4};
        std::string data(12 + tags.size() * 16, '\0');
        U32(data, 0, 0x10000);
        U16(data, 4, tags.size());
        for (size_t i = 0; i < tags.size(); ++i) {
            const size_t record = 12 + 16 * i, offset = data.size();
            data.replace(record, 4, tags[i]);
            U32(data, record + 8, offset);
            U32(data, record + 12, lengths[i]);
            data.resize(offset + lengths[i], '\0');
            if (tags[i] == "cmap") {
                U16(data, offset + 2, 1);
                U32(data, offset + 8, 12);
            }
            if (tags[i] == "head") {
                U32(data, offset + 12, 0x5f0f3cf5);
                U16(data, offset + 18, 1000);
            }
            if (tags[i] == "hhea")
                U16(data, offset + 34, 1);
            if (tags[i] == "maxp")
                U16(data, offset + 4, 1);
        }
        return data;
    }
}
namespace perlin::http {
    Response GetUrl(const std::string& url, const std::map<std::string, std::string>&, int timeout) {
        EXPECT_EQ(timeout, 10);
        requested.push_back(url);
        return replies[url];
    }
}

TEST(ThemeFontCache, FontNames) {
    EXPECT_EQ(ParseFontKind("MinecraftTen"), FontKind::Ten);
    EXPECT_EQ(ParseFontKind("minecraft_seven"), FontKind::Seven);
    EXPECT_EQ(ParseFontKind("MinecraftFive-Regular"), FontKind::Five);
    EXPECT_EQ(ParseFontKind("default"), FontKind::Bitmap);
    EXPECT_EQ(ParseFontKind("MinecraftTenInvalid"), FontKind::Bitmap);
}

TEST(ThemeFontCache, RejectsBrokenFonts) {
    const auto valid = Fixture();
    EXPECT_TRUE(themefonts::ValidTrueType(valid));
    EXPECT_FALSE(themefonts::ValidTrueType("<html>error</html>"));
    EXPECT_FALSE(themefonts::ValidTrueType(valid.substr(0, valid.size() - 1)));
    auto corrupt = valid;
    U32(corrupt, 12 + 8, 0xffffffff);
    EXPECT_FALSE(themefonts::ValidTrueType(corrupt));
}

TEST(ThemeFontCache, DownloadsOnlyWhatIsMissing) {
    const auto valid = Fixture();
    const test::TempDirectory sandbox;
    const auto& root = sandbox.Path();
    const auto ten = themefonts::CachePath(root, FontKind::Ten);
    const auto seven = themefonts::CachePath(root, FontKind::Seven);
    const auto five = themefonts::CachePath(root, FontKind::Five);
    const auto url = [](FontKind kind) {
        return std::string(themefonts::kSource) + ThemeFontFile(kind);
    };
    EXPECT_TRUE(file::Write(ten, "partial"));
    EXPECT_TRUE(file::Write(seven, valid));
    EXPECT_TRUE(file::Write(root / "font" / "minecraft-ten.ttf", "manual override"));
    replies[url(FontKind::Ten)] = {200, valid};
    replies[url(FontKind::Five)] = {200, "not a font"};
    int changed = 0;
    themefonts::Ensure(root, [&] {
        ++changed;
    });
    ASSERT_EQ(requested.size(), 2);
    EXPECT_EQ(requested[0], url(FontKind::Ten));
    EXPECT_EQ(requested[1], url(FontKind::Five));
    EXPECT_EQ(changed, 1);
    EXPECT_TRUE(themefonts::Cached(ten));
    EXPECT_TRUE(themefonts::Cached(seven));
    EXPECT_FALSE(themefonts::Cached(five));
    EXPECT_FALSE(fs::exists(ten.string() + ".part"));
    EXPECT_FALSE(fs::exists(five.string() + ".part"));
    EXPECT_EQ(file::Read(root / "font" / "minecraft-ten.ttf"), "manual override");
    requested.clear();
    replies[url(FontKind::Five)] = {200, valid};
    themefonts::Ensure(root, [&] {
        ++changed;
    });
    ASSERT_EQ(requested.size(), 1);
    EXPECT_EQ(requested[0], url(FontKind::Five));
    EXPECT_EQ(changed, 2);
    EXPECT_TRUE(themefonts::Cached(five));
    requested.clear();
    themefonts::Ensure(root, [&] {
        ++changed;
    });
    EXPECT_TRUE(requested.empty());
    EXPECT_EQ(changed, 2);
}
