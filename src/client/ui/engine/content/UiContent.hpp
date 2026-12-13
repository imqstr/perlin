#pragma once

#include "client/ui/engine/content/UiAssetTypes.hpp"
#include "client/ui/engine/util/LenientJson.hpp"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::ui::engine::content {
    struct UiPackFile {
        std::string mPath{};
        std::span<const std::byte> mBytes{};
    };

    struct UiPackInput {
        std::uint32_t mPackIndex{};
        std::span<const UiPackFile> mFiles{};
    };

    enum class ContentIssue : std::uint8_t {
        Limit,
        InvalidPath,
        InvalidJson,
        InvalidShape,
        InvalidFont,
        InvalidPixels
    };
    struct ContentError {
        ContentIssue mIssue{};
        std::uint32_t mPackIndex{};
        std::string mPath{};
        std::optional<JsonError> mJsonError{};
    };

    struct UiDocument {
        std::uint32_t mPackIndex{};
        LenientJson mJson;
    };
    struct UiDocumentSet {
        std::map<std::string, std::vector<UiDocument>, std::less<>> mByPath{};
        std::vector<std::string> mUiDefs{};
        std::vector<ContentError> mErrors{};
        [[nodiscard]] std::span<const UiDocument> globals() const;
    };

    struct LangInput {
        std::uint32_t mPackIndex{};
        std::span<const std::byte> mBytes{};
    };
    struct LangEntry {
        std::string mValue{};
        std::uint32_t mPackIndex{};
    };
    struct StringTable {
        std::map<std::string, LangEntry, std::less<>> mEntries{};
        std::size_t mFilesRead{};
        bool mLimitExceeded{};
    };

    struct BitmapInput {
        std::string mPath{};
        std::uint32_t mWidth{};
        std::uint32_t mHeight{};
        std::span<const std::byte> mRgba{};
    };
    struct FontPackInput {
        UiPackInput mPack{};
        std::span<const BitmapInput> mDecodedPages{};
    };
    struct FontInputs {
        std::span<const FontPackInput> mPacksLowestFirst{};
    };
    enum class FontFormat : std::uint8_t {
        Bitmap,
        TrueType,
        TrueTypeMsdf,
        Msdf
    };
    struct FontRange {
        std::uint32_t mFirst{};
        std::uint32_t mLast{};
    };
    struct FontFace {
        FontFormat mFormat{};
        std::string mFile{};
        std::string mAsciiFile{};
        std::string mUnicodePrefix{};
        std::vector<FontRange> mStartPages{};
        bool mLowPerformanceCompatible{ true };
        std::uint32_t mVersion{};
        float mTargetRenderSize{};
    };
    inline constexpr std::array<std::string_view, 6> NativeFontNames{ "DefaultFont", "RuneFont",        "UIFont",
                                                                      "UnicodeFont", "SmoothFontLatin", "SmoothSmall" };
    struct FontReference {
        std::string mName{};
        std::string mLanguage{};
        std::vector<FontRange> mRanges{};
        float mScale{};
        std::string mBoundName{};
        [[nodiscard]] std::string_view slot() const {
            return this->mBoundName.empty() ? this->mName : this->mBoundName;
        }
    };
    struct FontMetrics {
        float mScale{ 1 };
        float mWrapHeight{ 10 };
    };
    struct BitmapScaleRange {
        FontRange mRange{};
        float mScale{};
    };
    struct BitmapScales {
        float mBase{ 1 };
        std::vector<BitmapScaleRange> mRanges{};
    };
    struct FontAlias {
        std::vector<FontReference> mFonts{};
        float mScaleOverride{};
        FontMetrics mMetrics{};
    };
    inline constexpr std::size_t FontPageCells{ 256 };
    struct BitmapPage {
        FontPageKey mKey{};
        std::uint32_t mCellWidth{};
        std::uint32_t mCellHeight{};
        std::array<float, FontPageCells> mAdvances{};
        std::array<float, FontPageCells> mOffsets{};
        std::bitset<FontPageCells> mOccupied{};
    };
    struct SmoothPage {
        FontPageKey mMetricsKey{};
        std::optional<FontPageKey> mImage{};
        std::array<float, FontPageCells> mAdvances{};
    };
    struct FontBinary {
        std::uint32_t mPackIndex{};
        std::vector<std::byte> mBytes{};
    };
    struct GlyphRemap {
        std::uint32_t mPackIndex{};
        std::map<char32_t, char32_t> mGlyphs{};
    };
    struct FontData {
        std::optional<std::uint32_t> mMetadataPack{};
        std::uint32_t mMetadataVersion{};
        std::map<std::string, FontFace, std::less<>> mFaces{};
        std::map<std::string, FontAlias, std::less<>> mAliases{};
        std::optional<std::uint32_t> mEmoticonsPack{};
        std::map<std::string, char32_t, std::less<>> mEmoticons{};
        std::map<std::string, BitmapPage, std::less<>> mBitmaps{};
        std::map<std::string, SmoothPage, std::less<>> mSmooth{};
        std::map<std::string, GlyphRemap, std::less<>> mRemaps{};
        std::map<std::string, FontBinary, std::less<>> mFontBytes{};
        std::map<std::string, FontPageKey, std::less<>> mPageImages{};
        std::vector<std::string> mRegistrationOrder{};
        std::map<std::string, BitmapScales, std::less<>> mBitmapScales{};
    };

    [[nodiscard]] FontMetrics fontMetrics(const FontData& data, std::string_view name);
    [[nodiscard]] bool nativeFontName(std::string_view name);
    [[nodiscard]] UiDocumentSet buildUiDocumentSet(std::span<const UiPackInput> packsLowestFirst);
    [[nodiscard]] std::expected<FontData, ContentError> buildFontData(const FontInputs& inputs);
    [[nodiscard]] StringTable mergeLang(std::span<const LangInput> filesLowestFirst);
    [[nodiscard]] std::optional<NineSlice> parseNineSlice(const LenientValue& root);
} // namespace perlin::ui::engine::content
