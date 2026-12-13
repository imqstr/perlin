#include "client/ui/engine/text/TextMeasure.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/text/FontFaces.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include "client/ui/engine/util/Utf8Decode.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec4.hpp>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>
namespace perlin::ui::engine::text {
    FontCode MeasureContext::remap(char32_t source) const {
        return { source, this->mFaces.remap(this->mFace, source) };
    }
    FaceGlyph MeasureContext::resolve(FontCode code) {
        GlyphKey key{ this->mStyle.mFont, this->mOptions.mBackup, code.mSource, this->mWide, this->mStyle.mSize };
        if (auto it = this->mGlyphs.find(key); it != this->mGlyphs.end()) return it->second;
        auto g = this->mFaces.resolve(this->mFace, this->mBackup, code, this->mWide, this->mStyle.mSize);
        if (this->mGlyphs.size() >= 8192) this->mGlyphs.clear();
        this->mGlyphs.emplace(key, g);
        return g;
    }
    namespace {
        struct Format {
            std::uint32_t mTint{};
            bool mBold{};
            bool mItalic{};
            bool mRandom{};
            bool mUnder{};
            bool mStrike{};
        };
        struct SourceCode {
            FontCode mCode{};
            std::size_t mBegin{};
            std::size_t mEnd{};
        };
        struct Letter {
            char32_t mCode{};
            Format mFormat{};
            FaceGlyph mGlyph{};
            float mWidth{};
            float mDrawWidth{};
            std::size_t mBegin{};
            std::size_t mEnd{};
        };
        struct Line {
            std::vector<Letter> mLetters{};
            float mWidth{};
            std::size_t mBegin{};
            void add(Letter l) {
                this->mWidth += l.mWidth;
                this->mLetters.push_back(l);
            }
            void pop() {
                this->mWidth -= this->mLetters.back().mWidth;
                this->mLetters.pop_back();
            }
        };
        std::optional<unsigned> palette(char32_t c) {
            constexpr std::string_view Codes{ "0123456789abcdefghijmnpqstuv" };
            constexpr std::array<unsigned, 28> Rgb{ 0,        0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xffaa00,
                                                    0xaaaaaa, 0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff,
                                                    0xffff55, 0xffffff, 0xded605, 0xe3d4d1, 0xcecaca, 0x443a3b, 0x971607,
                                                    0xb4684d, 0xdeb12d, 0x11a036, 0x2cbaa8, 0x21497b, 0x9a5cc6, 0xec7214 };
            auto i = c <= 127 ? Codes.find(static_cast<char>(c)) : Codes.npos;
            if (i == Codes.npos) return {};
            auto v = Rgb[i];
            return (v >> 16) | (v & 0xff00) | ((v & 255) << 16);
        }
        bool apply(Format& f, char32_t c, const MeasureContext& ctx) {
            if (c == U'r')
                f = { ctx.mStyle.mColor };
            else if (c == U'l')
                f.mBold = true;
            else if (c == U'o')
                f.mItalic = true;
            else if (c == U'k')
                f.mRandom = true;
            else if (ctx.mOptions.mIgnoreColors && c == U'm')
                f.mStrike = true;
            else if (ctx.mOptions.mIgnoreColors && c == U'n')
                f.mUnder = true;
            else if (auto rgb = palette(c)) {
                if (!ctx.mOptions.mIgnoreColors) f.mTint = (f.mTint & 0xff000000U) | *rgb;
            } else
                return false;
            return true;
        }
        std::vector<SourceCode> codes(std::string_view input, MeasureContext& ctx) {
            std::vector<SourceCode> result{};
            const auto bytes = input.size();
            while (!input.empty()) {
                const auto begin = bytes - input.size();
                auto c = takeUtf8(input);
                if (!c) break;
                if (*c >= 0xfffe) {
                    if (!ctx.mOptions.mEditing) break;
                    *c = 0xfffd;
                }
                if (!ctx.mOptions.mEditing && *c == U':' && ctx.mFaces.mFonts) {
                    const auto end = input.find(':', 0);
                    if (end != input.npos && end <= 128) {
                        const auto& icons = ctx.mFaces.mFonts->mEmoticons;
                        if (auto it = icons.find(input.substr(0, end)); it != icons.end()) {
                            *c = it->second;
                            input.remove_prefix(end + 1);
                        }
                    }
                }
                const auto code = ctx.remap(*c);
                if (code.mValue >= 0xfffe) break;
                result.push_back({ code, begin, bytes - input.size() });
                if (code.mValue > 127 && code.mValue != 0xa0 && !iconCode(code.mValue) && !asciiCell(code.mValue))
                    ctx.mWide = true;
            }
            return result;
        }
        Letter letter(MeasureContext& ctx, FontCode code, Format f) {
            const auto c = code.mValue;
            auto g = ctx.resolve(code);
            const float w = combiningCode(c) || c == U'\n' ? 0 : std::clamp(g.mAdvance, 0.F, 65536.F) + (f.mBold ? 1.F : 0.F);
            return { c, f, g, w * g.mScale * ctx.mStyle.mSize, w * ctx.mStyle.mSize };
        }
        std::vector<Letter> formatted(MeasureContext& ctx, std::string_view input) {
            auto source = codes(input, ctx);
            std::vector<Letter> out{};
            out.reserve(source.size());
            Format f{ ctx.mStyle.mColor };
            for (std::size_t i{}; i < source.size(); ++i) {
                auto c = source[i].mCode;
                if (!ctx.mOptions.mEditing && c.mValue == 0xa7 && i + 1 < source.size()) {
                    auto shown = f;
                    const bool known = apply(f, source[++i].mCode.mValue, ctx);
                    if (!ctx.mOptions.mShowSymbol) continue;
                    if (known) shown.mTint = (shown.mTint & 0xffffff) | ((shown.mTint >> 25) << 24);
                    out.push_back(letter(ctx, c, shown));
                    continue;
                }
                auto& l = out.emplace_back(letter(ctx, c, f));
                l.mBegin = source[i].mBegin;
                l.mEnd = source[i].mEnd;
            }
            return out;
        }
        std::vector<Line> wrap(MeasureContext& ctx, const std::vector<Letter>& source, float limit) {
            std::vector<Line> lines(1);
            for (std::size_t pos{}; pos < source.size();) {
                if (source[pos].mCode == U'\n') {
                    lines.emplace_back().mBegin = source[pos].mEnd;
                    ++pos;
                    continue;
                }
                const auto start = pos;
                while (pos < source.size() && source[pos].mCode == U' ')
                    ++pos;
                auto word = pos;
                float width{}, spaces{};
                for (auto i = start; i < word; ++i)
                    spaces += source[i].mWidth;
                while (pos < source.size() && source[pos].mCode != U' ' && source[pos].mCode != U'\n')
                    width += source[pos++].mWidth;
                if (!lines.back().mLetters.empty() && lines.back().mWidth + spaces + width > limit && pos > word)
                    lines.emplace_back().mBegin = source[word].mBegin;
                else
                    for (auto i = start; i < word; ++i)
                        lines.back().add(source[i]);
                for (auto i = word; i < pos;) {
                    if (lines.back().mWidth + width <= limit || pos - i == 1) {
                        while (i < pos)
                            lines.back().add(source[i++]);
                        break;
                    }
                    auto first = i;
                    while (i < pos) {
                        auto hyphen = letter(ctx, ctx.remap(U'-'), source[i].mFormat);
                        auto extra = ctx.mOptions.mHideHyphen || source[i].mCode == U'-' || i + 1 == pos ? 0.F : hyphen.mWidth;
                        if (i > first && lines.back().mWidth + source[i].mWidth + extra > limit) break;
                        lines.back().add(source[i]);
                        width -= source[i].mWidth;
                        ++i;
                    }
                    if (i < pos) {
                        if (!ctx.mOptions.mHideHyphen && source[i - 1].mCode != U'-') {
                            auto hyphen = letter(ctx, ctx.remap(U'-'), source[i - 1].mFormat);
                            if (lines.back().mWidth + hyphen.mWidth <= limit) lines.back().add(hyphen);
                        }
                        lines.emplace_back().mBegin = source[i].mBegin;
                    }
                }
            }
            return lines;
        }
        void truncate(MeasureContext& ctx, Line& line, float limit) {
            auto dots =
                letter(ctx, ctx.remap(U'.'), line.mLetters.empty() ? Format{ ctx.mStyle.mColor } : line.mLetters.back().mFormat);
            if (!line.mLetters.empty()) line.pop();
            while (!line.mLetters.empty() && line.mWidth + 3 * dots.mWidth > limit)
                line.pop();
            if (3 * dots.mWidth <= limit)
                for (int i{}; i < 3; ++i)
                    line.add(dots);
        }
        unsigned shadowTint(unsigned c) {
            return (c & 0xff000000U) | (((c & 0xfcfcfcU) >> 2) & 0x3f3f3fU);
        }
        void decorations(TextLayout& layout, const Letter& l, float x, float y, float scale) {
            for (auto [draw, offset] : {
                     std::pair{ l.mFormat.mUnder,  8.F },
                     std::pair{ l.mFormat.mStrike, 4.F }
            }) {
                if (!draw) continue;
                TextGlyph glyph{};
                glyph.mQuad.mRect = { x, y + offset * scale, l.mDrawWidth, scale };
                glyph.mQuad.mColor = l.mFormat.mTint;
                glyph.mQuad.mFlags = static_cast<unsigned>(UiSample::Solid);
                layout.mGlyphs.push_back(glyph);
            }
        }
        void draw(MeasureContext& ctx, TextLayout& layout, const Letter& l, float x, float y, bool shadow, unsigned ordinal) {
            auto g = l.mGlyph;
            auto scale = g.mInkScale * ctx.mStyle.mSize;
            const bool random = l.mFormat.mRandom && !g.mIcon && l.mCode != U' ';
            if (random && ctx.mWide) g = ctx.resolve(ctx.remap(U'.'));
            if (shadow && g.mMode == UiSample::Msdf) return;
            if (l.mCode == U' ' || l.mCode == 0xa0 || l.mCode == 0 || g.mRect.z <= 0 || g.mRect.w <= 0) return;
            TextGlyph glyph{};
            auto& q = glyph.mQuad;
            q.mRect = g.mRect * scale;
            if (g.mMode == UiSample::Msdf && !g.mBackend) y += (scale - 1) * -4.F;
            if (combiningCode(l.mCode)) x -= g.mAdvance * scale;
            const auto delta = shadow ? (ctx.mWide ? .5F : 1.F) * scale : 0.F;
            q.mRect.x += x + delta;
            q.mRect.y += y + delta;
            q.mColor = g.mIcon ? (l.mFormat.mTint | 0xffffffU) : l.mFormat.mTint;
            if (shadow) q.mColor = shadowTint(q.mColor);
            q.mUvRect = g.mUv;
            q.mTexture = g.mTexture;
            q.mFlags =
                uiGlyphFlags(g.mMode, g.mBackend, scale, l.mFormat.mItalic, ctx.mStyle.mShadow && g.mMode == UiSample::Msdf);
            if (g.mMode == UiSample::Bitmap && g.mSmoothBitmap && ctx.mFaces.mSwitches.mLinearBitmapAtOddGuiScale
                && static_cast<unsigned>(ctx.mGuiScale + .5F) % 2)
                q.mFlags |= GlyphBitmapSmoothBit;
            if (random && !ctx.mWide) {
                auto [slot, inserted] = ctx.mCandidates.try_emplace({ g.mTexture, g.mBackend, g.mAdvance, g.mInkScale });
                auto& candidates = slot->second;
                if (inserted)
                    for (auto code : asciiSheet()) {
                        if (code == U' ' || (g.mBackend && (code < 33 || code > 126))) continue;
                        auto trial = ctx.resolve(ctx.remap(code));
                        if (trial.mOccupied && trial.mRect.z > 0 && trial.mAdvance == g.mAdvance && trial.mInkScale == g.mInkScale
                            && trial.mBackend == g.mBackend && trial.mMode == g.mMode && trial.mTexture == g.mTexture)
                            candidates.push_back(trial);
                    }
                if (!candidates.empty()) {
                    layout.mAnimated = true;
                    auto& variants = layout.mVariants.emplace_back();
                    glyph.mVariantSet = static_cast<std::uint32_t>(layout.mVariants.size());
                    unsigned seed = ordinal * 1664525U + 1013904223U;
                    for (auto& variant : variants) {
                        seed = 1664525U * seed + 1013904223U;
                        const auto& trial = candidates[(seed >> 8) % candidates.size()];
                        variant = { (trial.mRect - g.mRect) * scale, trial.mUv, trial.mTexture };
                    }
                }
            }
            layout.mGlyphs.push_back(glyph);
            if (l.mFormat.mBold) {
                q.mRect.x += (g.mAscii ? 1.F : .5F) * scale;
                layout.mGlyphs.push_back(glyph);
            }
        }
    } // namespace
    TextLayout measureText(MeasureContext& ctx, std::string_view text) {
        TextLayout layout{};
        if ((text.empty() && !ctx.mOptions.mEditing) || ctx.mStyle.mSize <= 0) return layout;
        auto letters = formatted(ctx, text);
        auto limit = ctx.mStyle.mWrapWidth > 0 ? ctx.mStyle.mWrapWidth : std::numeric_limits<float>::infinity();
        auto lines = wrap(ctx, letters, limit);
        const auto metrics = ctx.mFaces.metrics(ctx.mFace);
        const auto step = std::max(.01F, (metrics.mWrapHeight + ctx.mStyle.mLinePadding) * ctx.mStyle.mSize);
        const auto firstScale = metrics.mScale;
        const auto box = std::max(.01F, ((firstScale - 1) * 4 + 8 + ctx.mStyle.mLinePadding) * ctx.mStyle.mSize);
        if (ctx.mOptions.mMaxHeight > 0 && lines.size() > 1) {
            std::size_t count{ 1 };
            while (count < lines.size() && step * count + std::min(step, box) <= ctx.mOptions.mMaxHeight)
                ++count;
            if (count < lines.size()) {
                lines.resize(count);
                truncate(ctx, lines.back(), limit);
                layout.mUsingEllipses = true;
            }
        }
        for (const auto& line : lines) {
            layout.mLineWidths.push_back(line.mWidth);
            layout.mSize.x = std::max(layout.mSize.x, std::ceil(line.mWidth));
        }
        if (ctx.mOptions.mEditing) layout.mSize.x = std::max(layout.mSize.x, 1.F);
        layout.mSize.y = box + step * (lines.size() - 1);
        for (bool shadow : { true, false }) {
            if (shadow && !ctx.mStyle.mShadow) continue;
            unsigned ordinal{};
            for (std::size_t i{}; i < lines.size(); ++i) {
                auto& line = lines[i];
                auto available = ctx.mStyle.mWrapWidth > 0 ? ctx.mStyle.mWrapWidth : layout.mSize.x;
                float x = (available - line.mWidth)
                          * (ctx.mStyle.mAlign == TextAlign::Center  ? .5F
                             : ctx.mStyle.mAlign == TextAlign::Right ? 1.F
                                                                     : 0.F);
                x = std::round(x * ctx.mGuiScale) / ctx.mGuiScale;
                EditLine* edit{};
                if (ctx.mOptions.mEditing && !shadow) {
                    edit = &layout.mEditLines.emplace_back();
                    edit->mY = i * step;
                    edit->mHeight = box;
                    edit->mStops.push_back({ line.mBegin, x });
                }
                for (auto& l : line.mLetters) {
                    draw(ctx, layout, l, x, i * step, shadow, ordinal++);
                    if (!shadow) decorations(layout, l, x, i * step, ctx.mStyle.mSize);
                    x += l.mDrawWidth;
                    if (l.mFormat.mBold && !l.mGlyph.mAscii && !combiningCode(l.mCode)) x -= .5F * ctx.mStyle.mSize;
                    if (edit) edit->mStops.push_back({ l.mEnd, x });
                }
            }
        }
        return layout;
    }
} // namespace perlin::ui::engine::text
