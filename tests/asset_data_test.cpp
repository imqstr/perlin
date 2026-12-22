#include "ResourceFixture.hpp"
#include "client/platform/EmbeddedProvider.hpp"
#include "client/systems/entity/CapeGeometry.hpp"
#include "client/systems/text/FontProviderTables.hpp"
#include "util/JsonValue.hpp"
#include "util/ResourcePaths.hpp"
#include "util/Resources.hpp"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <regex>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace perlin;

namespace {
    int failures = 0;

    void Check(bool ok, const std::string& what) {
        if (!ok) {
            failures++;
            std::printf("FAIL: %s\n", what.c_str());
        }
    }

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
        Check(!plainOld.empty() && !shoulderOld.empty(), "legacy cape strings extracted");
        const std::string plainNew = resources::ReadText(resources::path::kCapeGeometryPlain);
        const std::string shoulderNew = resources::ReadText(resources::path::kCapeGeometryShoulder);
        Check(!plainNew.empty() && !shoulderNew.empty(), "cape geometry embedded and readable");
        Check(Canonical(plainOld) == Canonical(plainNew), "plain cape geometry equals original data");
        Check(Canonical(shoulderOld) == Canonical(shoulderNew),
              "shoulder cape geometry equals original data");
        Check(perlin::test::ReadResourceFixture(resourcesRoot / resources::path::kCapeGeometryPlain) ==
                  plainNew,
              "embedded plain cape equals source file");

        attachable::GeometryLibrary library;
        std::string error;
        Check(entity::LoadCapeGeometries(library, error), "cape geometries load: " + error);
        const attachable::Geometry* plain = library.Find(entity::kCapeGeometryPlainId);
        const attachable::Geometry* shoulder = library.Find(entity::kCapeGeometryShoulderId);
        Check(plain && shoulder, "both cape geometries registered");
        if (plain) {
            Check(plain->textureWidth == 64 && plain->textureHeight == 32,
                  "plain cape texture size preserved");
            Check(plain->bones.size() >= 5, "plain cape hierarchy preserved");
        }

        attachable::GeometryLibrary rejected;
        Check(!entity::LoadCapeGeometryText(rejected, "{", entity::kCapeGeometryPlainId, error),
              "malformed cape JSON rejected");
        Check(!entity::LoadCapeGeometryText(rejected, "{\"minecraft:geometry\":[]}",
                                            entity::kCapeGeometryPlainId, error),
              "empty geometry list rejected");
        Check(!entity::LoadCapeGeometryText(rejected, shoulderNew, entity::kCapeGeometryPlainId, error),
              "geometry missing the expected identifier rejected");
    }

    void CheckGlyphTables(const std::string& fontInc) {
        const std::vector<uint32_t> nonlatinOld = LegacyTable(fontInc, "kNonlatinChars");
        const std::vector<uint32_t> accentedOld = LegacyTable(fontInc, "kAccentedChars");
        ui::FontProviderTables tables;
        std::string error;
        Check(ui::LoadFontProviderTables(tables, error), "glyph tables load: " + error);
        Check(nonlatinOld.size() == ui::FontProviderTables::kNonlatinCells, "legacy nonlatin size");
        Check(accentedOld.size() == ui::FontProviderTables::kAccentedCells, "legacy accented size");
        Check(tables.nonlatin == nonlatinOld, "nonlatin glyph table equals original data");
        Check(tables.accented == accentedOld, "accented glyph table equals original data");

        ui::FontProviderTables scratch;
        Check(!ui::ParseFontProviderTables("not json", scratch, error), "non-JSON glyph tables rejected");
        Check(!ui::ParseFontProviderTables("{\"nonlatin\":[1],\"accented\":[]}", scratch, error),
              "wrong-size glyph table rejected");
        const std::string source = resources::ReadText(resources::path::kFontGlyphTables);
        const size_t open = source.find('[');
        const size_t comma = source.find(',', open);
        Check(comma != std::string::npos, "glyph fixture contains a first cell");
        if (comma != std::string::npos) {
            std::string oversized = source;
            oversized.insert(open + 1, "-5, ");
            Check(!ui::ParseFontProviderTables(oversized, scratch, error), "extra glyph rejected");

            // Replace one cell so each invalid value reaches validation after the size check.
            for (const char* invalid : {"-5", "0.5", "1114112", "null", "true", R"("65")"}) {
                std::string bad = source;
                bad.replace(open + 1, comma - open - 1, invalid);
                scratch = tables;
                error.clear();
                Check(!ui::ParseFontProviderTables(bad, scratch, error), "invalid glyph rejected");
                Check(error.find("not a code point") != std::string::npos, "glyph value diagnostic");
                Check(scratch.nonlatin == tables.nonlatin && scratch.accented == tables.accented,
                      "invalid glyph leaves both tables unchanged");
            }
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 3)
        return 2;
    const fs::path resourcesRoot = argv[1], legacyRoot = argv[2];
    RegisterEmbeddedResources();

    const std::string capeInc = perlin::test::ReadResourceFixture(legacyRoot / "CapeGeometry.inc");
    const std::string fontInc = perlin::test::ReadResourceFixture(legacyRoot / "FontProviderTables.inc");
    Check(!capeInc.empty() && !fontInc.empty(), "legacy fixtures readable");

    CheckCapeGeometries(resourcesRoot, capeInc);
    CheckGlyphTables(fontInc);
    if (failures == 0)
        std::puts("asset_data_test: ok");
    return failures == 0 ? 0 : 1;
}
