#include "client/systems/text/McFont.hpp"

#include "TempDirectory.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {
    bool CheckGlyphUpdates() {
        perlin::ui::McFont font;
        const auto initialRevision = font.Revision();
        int x = -1, y = -1, width = -1, height = -1;
        if (!font.DirtySince(initialRevision, x, y, width, height) || width != 0 || height != 0)
            return false;

        // A 16 x 16 page of 8-pixel glyphs fills a shelf from the bottom of the atlas.
        const std::vector<uint8_t> pixels(128 * 128 * 4, 255);
        font.AddGlyphPage(0xe0, pixels, 128, 128);
        font.Get(0xe000);
        font.Get(0xe001);
        font.Get(0xe000);
        if (font.Revision() != initialRevision + 2 ||
            !font.DirtySince(initialRevision, x, y, width, height) || x != 0 || y != font.AtlasHeight() - 8 ||
            width != 16 || height != 8)
            return false;

        for (uint32_t codePoint = 0xe002; codePoint <= 0xe0ff; ++codePoint)
            font.Get(codePoint);
        if (!font.DirtySince(initialRevision, x, y, width, height))
            return false;

        // The next insertion evicts the oldest dirty rectangles. A stale texture needs a full upload.
        font.AddGlyphPage(0xe1, pixels, 128, 128);
        font.Get(0xe100);
        return !font.DirtySince(initialRevision, x, y, width, height) &&
               font.DirtySince(font.Revision() - 1, x, y, width, height) && width == 8 && height == 8;
    }
}

int main() {
    if (!CheckGlyphUpdates()) {
        std::cerr << "glyph cache revision or upload rectangle mismatch\n";
        return 1;
    }
    auto& font = perlin::ui::McFont::Instance();
    font.UseBuiltin();
    const std::string rich = "prefix\nName \xc2\xa7"
                             "rplain";
    const std::string_view row(rich.data() + 7, rich.size() - 7);
    if (font.Width(row, 1.0f, true) != font.Width("\xc2\xa7"
                                                  "l" +
                                                  std::string(row)) ||
        font.Width(row) != font.Width(std::string(row))) {
        std::cerr << "inherited font width or zero-copy row differs\n";
        return 1;
    }
    const std::string label = "Player: \uE000";
    const float original = font.Width(label);
    if (font.Width(label, 2) != original * 2 || font.Width(label, 1, true) <= original)
        return 1;
    perlin::ui::McFont::SetJavaMetrics(true);
    float javaWidth = 0;
    for (size_t i = 0; i < label.size();) {
        uint32_t cp;
        if (!perlin::ui::McFont::Next(label, i, cp))
            return 1;
        javaWidth += font.Advance(cp);
    }
    if (font.Width(label) != javaWidth)
        return 1;
    perlin::ui::McFont::SetJavaMetrics(false);
    if (font.Width(label) != original)
        return 1;
    std::vector<uint8_t> detailed(1024 * 1024 * 4, 0);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            const size_t offset = (static_cast<size_t>(y) * 1024 + x) * 4;
            detailed[offset] = static_cast<uint8_t>(x * 3);
            detailed[offset + 1] = static_cast<uint8_t>(y * 3);
            detailed[offset + 2] = 173;
            detailed[offset + 3] = (x % 4 == 1 && y % 4 == 1) ? 255 : 0;
        }
    font.AddGlyphPage(0xe0, detailed, 1024, 1024);
    if (font.Width(label) != font.Width("Player: ") + 62) {
        std::cerr << "stale width after resource pack glyph change\n";
        return 1;
    }
    const auto icon = font.Get(0xe000);
    if (icon.width != 64 || icon.height != 64 || icon.top != -28 || icon.left != 0 || icon.advance != 62 ||
        !icon.colored) {
        std::cerr << "private-use icon metrics differ from native scan and build rules\n";
        return 1;
    }
    const int ax = std::lround(icon.u0 * font.AtlasWidth());
    const int ay = std::lround(icon.v0 * font.AtlasHeight());
    bool exactPixels = std::lround((icon.u1 - icon.u0) * font.AtlasWidth()) == 64 &&
                       std::lround((icon.v1 - icon.v0) * font.AtlasHeight()) == 64;
    for (int y = 0; y < 64 && exactPixels; y++)
        for (int x = 0; x < 64 && exactPixels; x++)
            for (int c = 0; c < 4; c++)
                if (font.Atlas()[((static_cast<size_t>(ay + y) * font.AtlasWidth()) + ax + x) * 4 + c] !=
                    detailed[(static_cast<size_t>(y) * 1024 + x) * 4 + c])
                    exactPixels = false;
    if (!exactPixels) {
        std::cerr << "resource-pack icon pixels were resampled or lost\n";
        return 1;
    }
    if (font.Width("§m§0§0") != 0) {
        std::cerr << "color-code metadata was decoded as an icon\n";
        return 1;
    }
    font.AddGlyphPage(0xf9, detailed, 1024, 1024);
    const auto outsidePrivateIcons = font.Get(0xf900);
    if (outsidePrivateIcons.width != 8 || outsidePrivateIcons.height != 8 || outsidePrivateIcons.colored ||
        outsidePrivateIcons.advance != 8.625f) {
        std::cerr << "ordinary unicode glyph incorrectly used private-use sizing\n";
        return 1;
    }
    const int fallbackWidth = font.Get('?').width;
    std::vector<uint8_t> page(256 * 256 * 4, 255);
    font.AddGlyphPage(0xe0, page, 256, 256);
    const bool customGlyph = font.Get(0xe000).width == 16;
    const perlin::test::TempDirectory sandbox;
    const auto file = sandbox.Path() / "glyphs.hex";
    std::ofstream(file) << "4E00:" << std::string(32, 'F') << '\n';
    const auto invalid = sandbox.Path() / "invalid.hex";
    std::ofstream(invalid) << "invalid:" << std::string(32, 'f') << '\n'
                           << "4E01:" << std::string(31, 'F') << '\n'
                           << "4E02:" << std::string(63, 'F') << "Z\n";
    if (font.LoadUnihexFile(invalid.string()))
        return 1;
    const bool loaded = font.LoadUnihexFile(file.string()) && font.HasUnihex();
    if (font.Get(0x4e00).width != 4 || font.LoadUnihexFile(invalid.string()) || !font.HasUnihex() ||
        font.Get(0x4e00).width != 4)
        return 1;
    const auto mixed = sandbox.Path() / "mixed.hex";
    std::ofstream(mixed, std::ios::binary) << "4E01:" << std::string(32, '0') << '\n'
                                           << "4e01:" << std::string(64, 'f') << "  \r\n";
    if (!font.LoadUnihexFile(mixed.string()) || font.Get(0x4e01).width != 8)
        return 1;
    font.UnloadLevelResources();
    font.UnloadLevelResources();
    const bool cleared = font.Builtin() && !font.HasUnihex() && !font.HasVanillaSheets() &&
                         font.TtfCount() == 0 && font.Get(0xe000).width == fallbackWidth;
    const bool reload = font.LoadUnihexFile(file.string()) && font.HasUnihex();

    if (!customGlyph || !loaded || !cleared || !reload)
        std::cerr << "font cache survived unload or failed to reload\n";
    return customGlyph && loaded && cleared && reload ? 0 : 1;
}
