#include "client/ui/engine/content/FontTables.hpp"

#include "client/ui/engine/content/PackParsing.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/util/HexDigit.hpp"
#include "client/ui/engine/util/JsonNumber.hpp"
#include "client/ui/engine/util/LenientJson.hpp"
#include "client/ui/engine/util/ResourcePath.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace perlin::ui::engine::content {
    bool nativeFontName(std::string_view name) {
        return std::ranges::find(NativeFontNames, name) != NativeFontNames.end();
    }
    FontMetrics fontMetrics(const FontData& data, std::string_view name) {
        if (auto alias = data.mAliases.find(name); alias != data.mAliases.end()) return alias->second.mMetrics;
        if (auto face = data.mFaces.find(name);
            face != data.mFaces.end()
            && (face->second.mFormat == FontFormat::TrueType || face->second.mFormat == FontFormat::TrueTypeMsdf))
            return { 4.F / 3.F, 7.5F };
        auto scaled = data.mBitmapScales.find(name);
        if (scaled != data.mBitmapScales.end()) return { scaled->second.mBase, 10.F * scaled->second.mBase };
        return {};
    }
} // namespace perlin::ui::engine::content
namespace perlin::ui::engine::content::detail {
    namespace {
        template <class F>
        bool eachEntry(LenientValue group, std::string_view nameField, F&& visit) {
            if (!group.exists()) return true;
            if (group.isArray()) {
                for (auto item : group.elements())
                    if (!visit(std::string_view{}, item)) return false;
                return true;
            }
            if (group.isObject() && !group.contains(nameField)) {
                for (const auto& member : group.lastMembers())
                    if (!visit(member.mKey, member.mValue)) return false;
                return true;
            }
            return visit(std::string_view{}, group);
        }
        bool fontRanges(
            LenientValue list, std::string_view firstKey, std::string_view lastKey, std::uint32_t maximum,
            std::vector<FontRange>& out
        ) {
            if (!list.exists()) return true;
            const auto visit = [&](LenientValue range) {
                auto first = jsonUnsigned(range.isObject() ? range.get(firstKey) : range, maximum);
                auto last = range.isObject() ? jsonUnsigned(range.get(lastKey), maximum) : first;
                if (!first || !last || *last < *first) return false;
                out.push_back({ *first, *last });
                return true;
            };
            if (!list.isArray()) return visit(list);
            for (auto item : list.elements())
                if (!visit(item)) return false;
            return true;
        }
        bool readFace(std::string_view key, LenientValue item, FontData& data) {
            const auto name = item.get("font_name").asString().value_or(key);
            if (name.empty() || !item.isObject()) return false;
            const auto format = item.get("font_format").asString().value_or("bitmap");
            FontFace face{};
            if (format == "bitmap")
                face.mFormat = FontFormat::Bitmap;
            else if (format == "msdf")
                face.mFormat = FontFormat::Msdf;
            else if (format == "ttf_msdf")
                face.mFormat = FontFormat::TrueTypeMsdf;
            else if (format == "ttf")
                face.mFormat = FontFormat::TrueType;
            else
                return true;
            face.mFile = item.get("font_file").asString().value_or("");
            face.mAsciiFile = item.get("ascii_font_file").asString().value_or("");
            face.mUnicodePrefix = item.get("unicode_file_prefix").asString().value_or("");
            for (const auto* path : { &face.mFile, &face.mAsciiFile, &face.mUnicodePrefix })
                if (!path->empty() && !validPackPath(*path)) return false;
            face.mVersion = jsonUnsigned(item.get("version")).value_or(0);
            face.mLowPerformanceCompatible = item.get("lowPerformanceCompatible").asBool().value_or(true);
            if (auto size = item.get("target_font_render_size"); size.exists()) {
                auto num = jsonNonnegativeFloat(size);
                if (!num) return false;
                face.mTargetRenderSize = *num;
            }
            constexpr std::uint32_t MaxFontPage{ 0x10FFFF / FontPageCells };
            if (!fontRanges(item.get("generate_pages_on_start"), "first_page", "last_page", MaxFontPage, face.mStartPages))
                return false;
            data.mRegistrationOrder.emplace_back(name);
            data.mFaces.insert_or_assign(std::string(name), std::move(face));
            return true;
        }
        bool readAlias(std::string_view key, LenientValue item, FontData& data) {
            const auto name = item.get("alias").asString().value_or(key);
            if (name.empty()) return false;
            FontAlias alias{};
            if (auto scale = item.get("font_scale_factor_override"); scale.exists()) {
                auto num = jsonFiniteFloat(scale);
                if (!num) return false;
                alias.mScaleOverride = *num;
            }
            auto refs = item.isObject() ? item.get("fonts") : item;
            const auto visit = [&](std::string_view refKey, LenientValue ref) {
                FontReference record{};
                record.mName = ref.isString() ? *ref.asString() : ref.get("font_reference").asString().value_or(refKey);
                if (record.mName.empty()) return false;
                record.mLanguage = ref.get("font_language_code").asString().value_or("");
                if (auto scale = ref.get("font_scale"); scale.exists()) {
                    auto num = jsonFiniteFloat(scale);
                    if (!num) return false;
                    record.mScale = *num;
                }
                constexpr std::uint32_t MaxCodepoint{ 0x10FFFF };
                if (!fontRanges(ref.get("font_ranges"), "first", "last", MaxCodepoint, record.mRanges)) return false;
                alias.mFonts.push_back(std::move(record));
                return true;
            };
            if (!eachEntry(refs, "font_reference", visit)) return false;
            FontMetrics metrics{ 0, 0 };
            for (auto& ref : alias.mFonts) {
                if (!nativeFontName(ref.mName) && !data.mAliases.contains(ref.mName) && !data.mFaces.contains(ref.mName))
                    ref.mBoundName = "DefaultFont";
                const auto slot = ref.slot();
                auto face = data.mFaces.find(slot);
                const bool bitmap = face != data.mFaces.end()
                                        ? face->second.mFormat == FontFormat::Bitmap
                                        : nativeFontName(slot) && slot != "SmoothFontLatin" && slot != "SmoothSmall";
                if (bitmap && !data.mAliases.contains(slot) && ref.mScale > 0 && !ref.mRanges.empty()) {
                    auto& scales = data.mBitmapScales[std::string(slot)];
                    scales.mBase = std::clamp(ref.mScale, .01F, 256.F);
                    for (const auto& range : ref.mRanges)
                        scales.mRanges.push_back({ range, scales.mBase });
                }
                const auto current = fontMetrics(data, slot);
                metrics.mScale = std::max(metrics.mScale, current.mScale);
                metrics.mWrapHeight = std::max(metrics.mWrapHeight, current.mWrapHeight);
            }
            if (metrics.mScale == 0) metrics = {};
            if (alias.mScaleOverride > 0) metrics.mScale = std::clamp(alias.mScaleOverride, .01F, 256.F);
            alias.mMetrics = metrics;
            data.mRegistrationOrder.emplace_back(name);
            data.mAliases.insert_or_assign(std::string(name), std::move(alias));
            return true;
        }
    } // namespace

    bool readFontMetadata(LenientValue root, FontData& data) {
        if (!root.isObject()) return false;
        data.mMetadataVersion = jsonUnsigned(root.get("version")).value_or(0);
        return eachEntry(root.get("fonts"), "font_name", [&](auto key, auto item) { return readFace(key, item, data); })
               && eachEntry(root.get("font_aliases"), "alias", [&](auto key, auto item) { return readAlias(key, item, data); });
    }
    bool readEmoticons(LenientValue root, FontData& data) {
        if (!root.isArray() && !root.isObject()) return false;
        if (root.contains("emoticons")) root = root.get("emoticons");
        return eachEntry(root, "name", [&](std::string_view key, LenientValue item) {
            auto name = item.get("name").asString().value_or(key);
            auto code = item.isObject() ? item.get("code") : item;
            if (name.empty()) return false;
            constexpr std::uint32_t MaxCodepoint{ 0x10FFFF }, SurrogateFirst{ 0xD800 }, SurrogateLast{ 0xDFFF };
            auto cp = jsonUnsigned(code, MaxCodepoint);
            if (auto hex = code.asString()) {
                if (hex->starts_with("0x") || hex->starts_with("0X")) hex->remove_prefix(2);
                std::uint32_t parsed{};
                auto [ptr, ec] = std::from_chars(hex->data(), hex->data() + hex->size(), parsed, HexDigitRadix);
                if (ec != std::errc{} || ptr != hex->data() + hex->size()) return false;
                cp = parsed;
            }
            if (!cp || *cp > MaxCodepoint || (*cp >= SurrogateFirst && *cp <= SurrogateLast)) return false;
            data.mEmoticons.insert_or_assign(std::string(name), static_cast<char32_t>(*cp));
            return true;
        });
    }
} // namespace perlin::ui::engine::content::detail
