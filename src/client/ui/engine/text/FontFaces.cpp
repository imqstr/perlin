#include "client/ui/engine/text/FontFaces.hpp"
#include "client/ui/engine/content/TextureRef.hpp"
#include "client/ui/engine/content/UiAssetTypes.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/text/GlyphAtlas.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec4.hpp>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
namespace perlin::ui::engine::text {
    namespace {
        constexpr unsigned Grid{ 16 }, CellCount{ 256 }, MaxPages{ 4096 };
        constexpr float Cell{ 1.F / Grid }, LayoutSize{ 8.F }, Inset{ .00015F };
        constexpr std::array<char32_t, CellCount> Sheet{
            192,  193,  194,  200,  202,  203,  205,  211,  212,  213,  218,  223,  227,  245,  287,  304,  305,  338,  339,
            350,  351,  372,  373,  382,  519,  167,  169,  8482, 174,  8211, 8216, 8217, 32,   33,   34,   35,   36,   37,
            38,   39,   40,   41,   42,   43,   44,   45,   46,   47,   48,   49,   50,   51,   52,   53,   54,   55,   56,
            57,   58,   59,   60,   61,   62,   63,   64,   65,   66,   67,   68,   69,   70,   71,   72,   73,   74,   75,
            76,   77,   78,   79,   80,   81,   82,   83,   84,   85,   86,   87,   88,   89,   90,   91,   92,   93,   94,
            95,   96,   97,   98,   99,   100,  101,  102,  103,  104,  105,  106,  107,  108,  109,  110,  111,  112,  113,
            114,  115,  116,  117,  118,  119,  120,  121,  122,  123,  124,  125,  126,  8220, 199,  252,  233,  226,  228,
            224,  229,  231,  234,  235,  232,  239,  238,  236,  196,  197,  201,  230,  198,  244,  246,  242,  251,  249,
            255,  214,  220,  162,  163,  165,  8359, 402,  225,  237,  243,  250,  241,  209,  170,  186,  191,  8221, 172,
            189,  188,  161,  171,  187,  9617, 9618, 9619, 9474, 9508, 9569, 9570, 9558, 9557, 9571, 9553, 9559, 9565, 9564,
            9563, 9488, 9492, 9524, 9516, 9500, 9472, 9532, 9566, 9567, 9562, 9556, 9577, 9574, 9568, 9552, 9580, 9575, 9576,
            9572, 9573, 9561, 9560, 9554, 9555, 9579, 9578, 9496, 9484, 9608, 9604, 9612, 9616, 9600, 945,  946,  915,  960,
            931,  963,  956,  964,  934,  920,  937,  948,  8734, 8709, 8712, 8745, 8801, 177,  8805, 8804, 8992, 8993, 247,
            8776, 176,  8729, 183,  8730, 8319, 178,  9632, 8212
        };
        std::string sheetName(std::string_view prefix, char32_t code) {
            constexpr std::string_view Hex{ "0123456789ABCDEF" };
            std::string stem(prefix);
            auto page = code / CellCount;
            stem += Hex[(page / Grid) % Grid];
            stem += Hex[page % Grid];
            return stem;
        }
        std::string_view stemOf(std::string_view name) {
            if (name.ends_with(".png") || name.ends_with(".tga")) name.remove_suffix(4);
            return name;
        }
        glm::vec4 cellUv(unsigned cell) {
            return { Cell * (cell % Grid) + Inset, Cell * (cell / Grid) + Inset, Cell - 2 * Inset, Cell - 2 * Inset };
        }
    } // namespace
    std::optional<unsigned> asciiCell(char32_t code) {
        if (code >= 32 && code <= 126) return static_cast<unsigned>(code);
        auto it = std::ranges::find(Sheet, code);
        return it == Sheet.end() ? std::nullopt : std::optional<unsigned>(static_cast<unsigned>(it - Sheet.begin()));
    }
    std::span<const char32_t> asciiSheet() {
        return Sheet;
    }
    bool iconCode(char32_t code) {
        return code >= 0xe000 && code <= 0xf8ff;
    }
    bool combiningCode(char32_t code) {
        return code == 0xe31 || (code >= 0xe34 && code <= 0xe3a) || (code >= 0xe47 && code <= 0xe4e);
    }
    FontFaces::FontFaces(IUiAssets& assets, IUiJobs& jobs, IUiRenderBackend& backend) : mAssets(assets), mAtlas(jobs, backend) {
    }
    void FontFaces::reset() {
        this->mPages.clear();
        this->mUntrackedPending = false;
        this->mAtlas.clear();
        this->mWarmFace = 0;
        this->mWarmCode = 32;
        this->mWarmSources.clear();
        if (!this->mFonts) return;
        std::set<const content::FontBinary*> present{};
        for (const auto& [name, font] : this->mFonts->mFaces) {
            if (font.mFormat != content::FontFormat::TrueType && font.mFormat != content::FontFormat::TrueTypeMsdf) continue;
            auto source = this->binary(font.mFile);
            if (source && present.insert(source).second) this->mWarmSources.push_back(source);
        }
    }
    void FontFaces::setFonts(std::shared_ptr<const content::FontData> fonts) {
        this->mFonts = std::move(fonts);
        this->reset();
        this->update();
    }
    bool FontFaces::update() {
        bool changed = this->mAtlas.collect();
        changed |= std::exchange(this->mUntrackedPending, false);
        for (auto& [key, ref] : this->mPages)
            if (!ref) {
                ref = this->mAssets.fontPage({ key.first, key.second });
                changed |= ref.has_value();
            }
        constexpr unsigned Batch{ 95 };
        for (unsigned n{}; n < Batch && this->mWarmFace < this->mWarmSources.size() && this->mAtlas.hasWarmCapacity(); ++n) {
            this->mAtlas.request(this->mFonts, *this->mWarmSources[this->mWarmFace], this->mWarmCode, 1, GlyphUse::Warmup);
            if (++this->mWarmCode > 126) {
                this->mWarmCode = 32;
                ++this->mWarmFace;
            }
        }
        return changed;
    }
    std::string FontFaces::localized(std::string_view stem) const {
        if (!this->mLocale.empty() && stem.starts_with("font/")) {
            auto path = "texts/" + this->mLocale + "/" + std::string(stem);
            if (this->mFonts->mPageImages.contains(path) || this->mFonts->mSmooth.contains(path)
                || this->mFonts->mBitmaps.contains(path) || this->mFonts->mFontBytes.contains(path)
                || this->mFonts->mRemaps.contains(path))
                return path;
        }
        return std::string(stem);
    }
    std::optional<content::TextureRef> FontFaces::texture(const content::FontPageKey& key) {
        auto address = std::pair{ key.mPath, key.mPackIndex };
        if (auto it = this->mPages.find(address); it != this->mPages.end()) return it->second;
        auto ref = this->mAssets.fontPage(key);
        if (this->mPages.size() < MaxPages)
            this->mPages.emplace(std::move(address), ref);
        else if (!ref)
            this->mUntrackedPending = true;
        return ref;
    }
    const content::FontBinary* FontFaces::binary(std::string_view name) const {
        for (auto suffix : { "", ".ttf", ".otf", ".ttc", ".otc" }) {
            auto it = this->mFonts->mFontBytes.find(this->localized(std::string(name) + suffix));
            if (it != this->mFonts->mFontBytes.end()) return &it->second;
        }
        return nullptr;
    }
    std::optional<FaceGlyph> FontFaces::bitmap(std::string_view stem, unsigned cell, bool ascii, bool icon) {
        auto found = this->mFonts->mBitmaps.find(this->localized(stemOf(stem)));
        if (found == this->mFonts->mBitmaps.end()) return {};
        const auto& page = found->second;
        auto ref = this->texture(page.mKey);
        if (!ref) return {};
        FaceGlyph g{};
        g.mRect = { page.mOffsets[cell],
                    icon ? (LayoutSize - page.mCellHeight) / 2.F : 0,
                    icon ? float(page.mCellWidth) : LayoutSize,
                    icon ? float(page.mCellHeight) : LayoutSize };
        g.mAdvance = page.mAdvances[cell];
        g.mUv = cellUv(cell);
        g.mTexture = uiTextureWord(*ref);
        g.mOccupied = page.mOccupied.test(cell);
        g.mAscii = ascii;
        g.mSmoothBitmap = page.mCellWidth > 8 || page.mCellHeight > 8;
        g.mIcon = icon;
        return g;
    }
    std::optional<FaceGlyph> FontFaces::face(const content::FontFace& font, char32_t code, bool wide, float size) {
        if (font.mFormat == content::FontFormat::Bitmap) {
            auto cell = asciiCell(code);
            if (!wide && cell && !font.mAsciiFile.empty()) return this->bitmap(font.mAsciiFile, *cell, true, false);
            if (font.mUnicodePrefix.empty()) return {};
            return this->bitmap(sheetName(font.mUnicodePrefix, code), code % CellCount, false, iconCode(code));
        }
        if (font.mFormat == content::FontFormat::Msdf) {
            auto page = this->mFonts->mSmooth.find(this->localized(sheetName(font.mFile, code)));
            if (page == this->mFonts->mSmooth.end() || !page->second.mImage) return {};
            auto ref = this->texture(*page->second.mImage);
            if (!ref) return {};
            FaceGlyph g{};
            auto cell = code % CellCount;
            g.mTexture = uiTextureWord(*ref);
            g.mMode = UiSample::Msdf;
            g.mUv = cellUv(cell);
            g.mAdvance = page->second.mAdvances[cell];
            g.mOccupied = g.mAdvance > 0;
            g.mRect = { 0, 0, LayoutSize, LayoutSize };
            return g;
        }
        auto bytes = this->binary(font.mFile);
        if (!bytes) return {};
        auto glyph = this->mAtlas.request(this->mFonts, *bytes, code, size);
        if (!glyph) return {};
        FaceGlyph g{};
        g.mTexture = glyph->mTexture;
        g.mAdvance = glyph->mAdvance;
        g.mRect = glyph->mRect;
        g.mUv = glyph->mUv;
        g.mBackend = true;
        g.mMode = UiSample::Bitmap;
        g.mSmoothBitmap = true;
        g.mInkScale = 4.F / 3.F;
        return g;
    }
    std::string_view FontFaces::slot(std::string_view name) {
        if (name.empty() || name == "default") return "DefaultFont";
        if (name == "unicode") return "UnicodeFont";
        if (name == "smooth") return "SmoothFontLatin";
        if (name == "rune") return "RuneFont";
        return name;
    }
    content::FontMetrics FontFaces::metrics(std::string_view name) const {
        name = FontFaces::slot(name);
        if (name == "UIFont") {
            if (this->mLocale == "ja_JP")
                name = "SmoothSmall";
            else
                return {};
        }
        return this->mFonts ? content::fontMetrics(*this->mFonts, name) : content::FontMetrics{};
    }
    const content::FontAlias* FontFaces::alias(std::string_view name) const {
        if (name == "UIFont") return nullptr;
        auto it = this->mFonts->mAliases.find(name);
        return it != this->mFonts->mAliases.end() && !it->second.mFonts.empty() ? &it->second : nullptr;
    }
    std::optional<FaceGlyph>
    FontFaces::named(std::string_view name, char32_t code, bool wide, float size, unsigned depth, unsigned& budget) {
        if (depth >= 12 || !budget) return {};
        --budget;
        if (name == "UIFont" && this->mLocale == "ja_JP") name = "SmoothSmall";
        if (const auto* alias = this->alias(name)) {
            const auto& refs = alias->mFonts;
            unsigned visits{};
            for (const auto& ref : refs) {
                if (++visits > 128 || !budget) break;
                if (&ref != &refs.back()
                    && ((!ref.mLanguage.empty() && ref.mLanguage != this->mLocale)
                        || (!ref.mRanges.empty()
                            && !std::ranges::any_of(ref.mRanges, [&](auto r) { return code >= r.mFirst && code <= r.mLast; }))))
                    continue;

                if (auto g = this->named(ref.slot(), code, wide, size, depth + 1, budget);
                    g && (&ref == &refs.back() || g->mOccupied || code == U' ' || combiningCode(code)))
                    return g;
            }
            return {};
        }
        auto it = name == "UIFont" ? this->mFonts->mFaces.end() : this->mFonts->mFaces.find(name);
        content::FontFace builtin{};
        if (it == this->mFonts->mFaces.end()) {
            if (name == "SmoothFontLatin" || name == "SmoothSmall") {
                builtin.mFormat = content::FontFormat::Msdf;
                builtin.mFile = "font/smooth/smooth_";
            } else if (name == "DefaultFont" || name == "UIFont" || name == "UnicodeFont" || name == "RuneFont") {
                if (name != "UnicodeFont") builtin.mAsciiFile = name == "RuneFont" ? "font/ascii_sga" : "font/default8";
                if (name != "RuneFont") builtin.mUnicodePrefix = "font/glyph_";
            } else
                return {};
        }
        auto g = this->face(it == this->mFonts->mFaces.end() ? builtin : it->second, code, wide, size);
        if (g && g->mIcon) g->mInkScale = this->metrics(name).mScale;
        return g;
    }
    float FontFaces::measurementScale(std::string_view name, char32_t code) const {
        name = FontFaces::slot(name);
        if (name == "UIFont") {
            if (this->mLocale != "ja_JP") return 1;
            name = "SmoothSmall";
        }
        if (const auto* alias = this->alias(name)) {
            for (const auto& ref : alias->mFonts)
                if (ref.mScale > 0 && (ref.mLanguage.empty() || ref.mLanguage == this->mLocale)
                    && (ref.mRanges.empty() || std::ranges::any_of(ref.mRanges, [&](auto range) {
                            return code >= range.mFirst && code <= range.mLast;
                        })))
                    return std::clamp(ref.mScale, .01F, 256.F);
            return alias->mMetrics.mScale;
        }
        if (auto it = this->mFonts->mBitmapScales.find(name); it != this->mFonts->mBitmapScales.end()) {
            for (const auto& entry : it->second.mRanges)
                if (code >= entry.mRange.mFirst && code < entry.mRange.mLast) return entry.mScale;
            return it->second.mBase;
        }
        return this->metrics(name).mScale;
    }
    std::optional<std::uint32_t> FontFaces::texturePage(std::uint32_t word) const {
        return this->mAtlas.texturePage(word);
    }
    char32_t FontFaces::remap(std::string_view name, char32_t code) const {
        if (!this->mFonts) return code;
        name = FontFaces::slot(name);
        constexpr unsigned MaxAliasDepth{ 12 };
        for (unsigned depth{}; depth < MaxAliasDepth; ++depth) {
            if (name == "UIFont" && this->mLocale == "ja_JP") name = "SmoothSmall";
            if (const auto* alias = this->alias(name)) {
                name = alias->mFonts.back().slot();
                continue;
            }
            if (name == "UIFont") return code;
            auto face = this->mFonts->mFaces.find(name);
            std::string_view prefix{};
            if (face != this->mFonts->mFaces.end() && face->second.mFormat == content::FontFormat::Msdf)
                prefix = face->second.mFile;
            else if (face == this->mFonts->mFaces.end() && (name == "SmoothFontLatin" || name == "SmoothSmall"))
                prefix = "font/smooth/smooth_";
            else
                return code;
            auto path = std::string(prefix.substr(0, prefix.rfind('/') + 1)) + "remapping.dat";
            const auto remap = this->mFonts->mRemaps.find(this->localized(path));
            if (remap != this->mFonts->mRemaps.end()) {
                auto found = remap->second.mGlyphs.find(code);
                if (found != remap->second.mGlyphs.end()) return found->second;
            }
            return code;
        }
        return code;
    }
    FaceGlyph FontFaces::resolve(std::string_view faceName, std::string_view backup, FontCode code, bool wide, float size) {
        if (!this->mFonts) return {};
        auto glyphCode = [](char32_t value) {
            if (value == 0 || value == 0xa0) return U' ';
            return value >= 0x10000 ? U'\ufffd' : value;
        };
        unsigned budget{ 128 };
        auto g = this->named(FontFaces::slot(faceName), glyphCode(code.mValue), wide, size, 0, budget);
        if (!g && !backup.empty() && backup != faceName)
            g = this->named(FontFaces::slot(backup), glyphCode(this->remap(backup, code.mSource)), wide, size, 0, budget);
        if (!g) g = this->bitmap("font/notfound", 0xfd, false, false);
        auto result = g.value_or(FaceGlyph{});
        result.mScale = this->measurementScale(faceName, code.mValue);
        return result;
    }
} // namespace perlin::ui::engine::text
