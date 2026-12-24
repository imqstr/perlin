#include "ResourceFixture.hpp"
#include "client/platform/EmbeddedProvider.hpp"
#include "client/systems/entity/CapeGeometry.hpp"
#include "client/systems/text/FontProviderTables.hpp"
#include "util/JsonValue.hpp"
#include "util/ResourcePaths.hpp"
#include "util/Resources.hpp"
#include "../support/TestData.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <cstdint>
#include <filesystem>
#include <regex>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace perlin;

namespace {

    std::string LegacyRawString(const std::string& inc, const std::string& name) {
        const std::regex re(name + R"re( = R"CAPE\(([\s\S]*?)\)CAPE")re");
        std::smatch match;
        return std::regex_search(inc, match, re) ? match[1].str() : std::string();
    }

    std::vector<uint32_t> LegacyTable(const std::string& inc, const std::string& name) {
        const size_t at = inc.find(name);
        const size_t open = inc.find('{', at);
        const size_t close = inc.find("};", open);
        std::vector<uint32_t> out;
        const std::regex hex("0x[0-9A-Fa-f]+");
        const std::string body = inc.substr(open, close - open);
        for (auto it = std::sregex_iterator(body.begin(), body.end(), hex); it != std::sregex_iterator();
             ++it)
            out.push_back(static_cast<uint32_t>(std::stoul(it->str(), nullptr, 16)));
        return out;
    }

    std::string Canonical(const std::string& text) {
        json::Value value;
        std::string err;
        if (!json::Value::Parse(text, value, err))
            return "<invalid: " + err + ">";
        return value.Dump();
    }

    void CheckCapeGeometries(const fs::path& resourcesRoot, const std::string& capeInc) {
        const std::string plainOld = LegacyRawString(capeInc, "kNoShoulder");
        const std::string shoulderOld = LegacyRawString(capeInc, "kShoulder");
        EXPECT_FALSE(plainOld.empty()) << "legacy cape strings extracted";
        EXPECT_FALSE(shoulderOld.empty());
        const std::string plainNew = resources::ReadText(resources::path::kCapeGeometryPlain);
        const std::string shoulderNew = resources::ReadText(resources::path::kCapeGeometryShoulder);
        EXPECT_FALSE(plainNew.empty()) << "cape geometry embedded and readable";
        EXPECT_FALSE(shoulderNew.empty());
        EXPECT_EQ(Canonical(plainOld), Canonical(plainNew)) << "plain cape geometry equals original data";
        EXPECT_EQ(Canonical(shoulderOld), Canonical(shoulderNew))
            << "shoulder cape geometry equals original data";
        EXPECT_EQ(perlin::test::ReadResourceFixture(resourcesRoot / resources::path::kCapeGeometryPlain),
                  plainNew)
            << "embedded plain cape equals source file";

        attachable::GeometryLibrary library;
        std::string error;
        EXPECT_TRUE(entity::LoadCapeGeometries(library, error)) << "cape geometries load: " + error;
        const attachable::Geometry* plain = library.Find(entity::kCapeGeometryPlainId);
        const attachable::Geometry* shoulder = library.Find(entity::kCapeGeometryShoulderId);
        ASSERT_TRUE(plain) << "both cape geometries registered";
        EXPECT_TRUE(shoulder);
        if (plain) {
            EXPECT_EQ(plain->textureWidth, 64) << "plain cape texture size preserved";
            EXPECT_EQ(plain->textureHeight, 32);
            EXPECT_GE(plain->bones.size(), 5) << "plain cape hierarchy preserved";
        }

        attachable::GeometryLibrary rejected;
        EXPECT_FALSE(entity::LoadCapeGeometryText(rejected, "{", entity::kCapeGeometryPlainId, error))
            << "malformed cape JSON rejected";
        EXPECT_FALSE(entity::LoadCapeGeometryText(rejected, "{\"minecraft:geometry\":[]}",
                                                  entity::kCapeGeometryPlainId, error))
            << "empty geometry list rejected";
        EXPECT_FALSE(entity::LoadCapeGeometryText(rejected, shoulderNew, entity::kCapeGeometryPlainId, error))
            << "geometry missing the expected identifier rejected";
    }

    void CheckGlyphTables(const std::string& fontInc) {
        const std::vector<uint32_t> nonlatinOld = LegacyTable(fontInc, "kNonlatinChars");
        const std::vector<uint32_t> accentedOld = LegacyTable(fontInc, "kAccentedChars");
        ui::FontProviderTables tables;
        std::string error;
        EXPECT_TRUE(ui::LoadFontProviderTables(tables, error)) << "glyph tables load: " + error;
        EXPECT_EQ(nonlatinOld.size(), ui::FontProviderTables::kNonlatinCells) << "legacy nonlatin size";
        EXPECT_EQ(accentedOld.size(), ui::FontProviderTables::kAccentedCells) << "legacy accented size";
        EXPECT_EQ(tables.nonlatin, nonlatinOld) << "nonlatin glyph table equals original data";
        EXPECT_EQ(tables.accented, accentedOld) << "accented glyph table equals original data";

        ui::FontProviderTables scratch;
        EXPECT_FALSE(ui::ParseFontProviderTables("not json", scratch, error))
            << "non-JSON glyph tables rejected";
        EXPECT_FALSE(ui::ParseFontProviderTables("{\"nonlatin\":[1],\"accented\":[]}", scratch, error))
            << "wrong-size glyph table rejected";
        const std::string source = resources::ReadText(resources::path::kFontGlyphTables);
        const size_t open = source.find('[');
        const size_t comma = source.find(',', open);
        EXPECT_NE(comma, std::string::npos) << "glyph fixture contains a first cell";
        if (comma != std::string::npos) {
            std::string oversized = source;
            oversized.insert(open + 1, "-5, ");
            EXPECT_FALSE(ui::ParseFontProviderTables(oversized, scratch, error)) << "extra glyph rejected";

            // Replace one cell so each invalid value reaches validation after the size check.
            for (const char* invalid : {"-5", "0.5", "1114112", "null", "true", R"("65")"}) {
                std::string bad = source;
                bad.replace(open + 1, comma - open - 1, invalid);
                scratch = tables;
                error.clear();
                EXPECT_FALSE(ui::ParseFontProviderTables(bad, scratch, error)) << "invalid glyph rejected";
                EXPECT_THAT(error, testing::HasSubstr("not a code point")) << "glyph value diagnostic";
                EXPECT_EQ(scratch.nonlatin, tables.nonlatin) << "invalid glyph leaves both tables unchanged";
                EXPECT_EQ(scratch.accented, tables.accented);
            }
        }
    }
}

TEST(AssetData, CapeGeometriesMatchTheOldTable) {
    RegisterEmbeddedResources();
    const std::string legacy = perlin::test::ReadResourceFixture(
        perlin::test::sourcePath("tests/core/data/legacy/CapeGeometry.inc"));
    ASSERT_FALSE(legacy.empty());
    CheckCapeGeometries(perlin::test::sourcePath("resources"), legacy);
}

TEST(AssetData, GlyphTablesMatchTheOldTable) {
    RegisterEmbeddedResources();
    const std::string legacy = perlin::test::ReadResourceFixture(
        perlin::test::sourcePath("tests/core/data/legacy/FontProviderTables.inc"));
    ASSERT_FALSE(legacy.empty());
    CheckGlyphTables(legacy);
}
