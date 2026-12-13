#include "client/ui/engine/content/UiContent.hpp"

#include "client/ui/engine/content/FontPaths.hpp"
#include "client/ui/engine/content/FontTables.hpp"
#include "client/ui/engine/content/PackParsing.hpp"
#include "client/ui/engine/content/UiAssetTypes.hpp"
#include "client/ui/engine/util/HexDigit.hpp"
#include "client/ui/engine/util/ResourcePath.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace perlin::ui::engine::content {
    namespace {
        struct Asset {
            const UiPackFile* mFile{};
            const BitmapInput* mPixels{};
            std::uint32_t mPack{};
            std::size_t mLayer{};
        };
        std::string_view imageStem(std::string_view path) {
            if (path.ends_with(".png") || path.ends_with(".tga")) path.remove_suffix(4);
            return path;
        }
        bool trueTypePath(std::string_view path) {
            return path.ends_with(".ttf") || path.ends_with(".otf") || path.ends_with(".ttc") || path.ends_with(".otc");
        }
        std::optional<unsigned> pageSuffix(std::string_view stem) {
            if (stem.size() < 2) return {};
            auto hi = hexDigitValue(stem[stem.size() - 2]), lo = hexDigitValue(stem.back());
            if (hi < 0 || lo < 0) return {};
            return static_cast<unsigned>(hi) * HexDigitRadix + static_cast<unsigned>(lo);
        }
        struct FacePaths {
            std::set<std::string, std::less<>> mAscii{};
            std::set<std::string, std::less<>> mUnicode{};
            std::set<std::string, std::less<>> mSmooth{};
            std::set<std::string, std::less<>> mRemap{};
            std::set<std::string, std::less<>> mTrueType{};
            explicit FacePaths(const FontData& data) {
                for (const auto& [name, face] : data.mFaces) {
                    if (face.mFormat == FontFormat::Bitmap) {
                        if (!face.mAsciiFile.empty()) this->mAscii.emplace(imageStem(face.mAsciiFile));
                        if (!face.mUnicodePrefix.empty()) this->mUnicode.emplace(face.mUnicodePrefix);
                    } else if (face.mFormat == FontFormat::Msdf && !face.mFile.empty()) {
                        this->mSmooth.emplace(face.mFile);
                        this->mRemap.emplace(face.mFile.substr(0, face.mFile.rfind('/') + 1) + "remapping.dat");
                    } else if (!face.mFile.empty()) {
                        this->mTrueType.emplace(face.mFile);
                        if (!trueTypePath(face.mFile))
                            for (auto suffix : { ".ttf", ".otf", ".ttc", ".otc" })
                                this->mTrueType.emplace(face.mFile + suffix);
                    }
                }
            }
            bool smoothStem(std::string_view stem) const {
                return pageSuffix(stem) && this->mSmooth.contains(stem.substr(0, stem.size() - 2));
            }
            std::optional<unsigned> unicodePage(std::string_view stem) const {
                if (stem.size() < 2) return {};
                auto prefix = stem.substr(0, stem.size() - 2);
                if (!(isFontPath(stem) && resourceFileName(prefix) == "glyph_") && !this->mUnicode.contains(prefix)) return {};
                return pageSuffix(stem);
            }
        };
        using AssetMap = std::map<std::string, Asset, std::less<>>;
        std::expected<AssetMap, ContentError> indexAssets(const FontInputs& inputs) {
            AssetMap assets{};
            if (inputs.mPacksLowestFirst.size() > detail::MaxPackLayers)
                return std::unexpected(ContentError{ ContentIssue::Limit, 0, {}, {} });
            std::size_t count{}, layer{};
            for (const auto& input : inputs.mPacksLowestFirst) {
                const auto& pack = input.mPack;
                if (pack.mFiles.size() > detail::MaxPackFiles - count
                    || input.mDecodedPages.size() > detail::MaxPackFiles - count - pack.mFiles.size())
                    return std::unexpected(ContentError{ ContentIssue::Limit, pack.mPackIndex, {}, {} });
                count += pack.mFiles.size() + input.mDecodedPages.size();
                ++layer;
                for (const auto& file : pack.mFiles) {
                    if (!validPackPath(file.mPath))
                        return std::unexpected(
                            ContentError{ ContentIssue::InvalidPath, pack.mPackIndex, file.mPath.substr(0, MaxPackPath), {} }
                        );
                    assets.insert_or_assign(file.mPath, Asset{ &file, nullptr, pack.mPackIndex, layer });
                }
                for (const auto& page : input.mDecodedPages) {
                    if (!validPackPath(page.mPath))
                        return std::unexpected(
                            ContentError{ ContentIssue::InvalidPath, pack.mPackIndex, page.mPath.substr(0, MaxPackPath), {} }
                        );
                    auto& asset = assets[page.mPath];
                    if (asset.mLayer != layer) asset = { nullptr, nullptr, pack.mPackIndex, layer };
                    asset.mPixels = &page;
                }
            }
            return assets;
        }

        int imagePriority(std::string_view path) {
            if (path.ends_with(".png")) return 2;
            if (path.ends_with(".tga")) return 1;
            return 0;
        }
    } // namespace

    std::expected<FontData, ContentError> buildFontData(const FontInputs& inputs) {
        auto indexed = indexAssets(inputs);
        if (!indexed) return std::unexpected(std::move(indexed.error()));
        const auto& assets = *indexed;
        FontData data{};
        detail::DomBudget budget{};
        for (std::string_view path : { "font/font_metadata.json", "font/emoticons.json" }) {
            const auto it = assets.find(path);
            if (it == assets.end() || !it->second.mFile) continue;
            const auto pack = it->second.mPack;
            auto doc = budget.parse(*it->second.mFile, pack);
            if (!doc) return std::unexpected(std::move(doc.error()));
            const auto metadata = path == "font/font_metadata.json";
            if (!(metadata ? detail::readFontMetadata(doc->root(), data) : detail::readEmoticons(doc->root(), data)))
                return std::unexpected(ContentError{ ContentIssue::InvalidShape, pack, std::string(path), {} });
            (metadata ? data.mMetadataPack : data.mEmoticonsPack) = pack;
        }
        const FacePaths faces{ data };
        for (const auto& [path, asset] : assets) {
            auto stem = imageStem(path);
            if (!(stem != path || asset.mPixels || resourceFileName(path).find('.') == std::string_view::npos)) continue;
            if (!isFontPath(path) && !faces.mAscii.contains(stem) && !faces.unicodePage(stem) && !faces.smoothStem(stem))
                continue;
            auto candidate = data.mPageImages.find(stem);
            if (candidate != data.mPageImages.end()) {
                const auto& previous = candidate->second.mPath;
                const auto& prevAsset = assets.at(previous);
                if (prevAsset.mLayer > asset.mLayer
                    || (prevAsset.mLayer == asset.mLayer && imagePriority(previous) >= imagePriority(path)))
                    continue;
            }
            data.mPageImages.insert_or_assign(std::string(stem), FontPageKey{ path, asset.mPack });
        }
        constexpr std::size_t MaxPixelBytes{ 256U << 20 }, MaxBinaryBytes{ 256U << 20 }, MaxFontBytes{ 64U << 20 };
        std::size_t pixelBytes{}, binaryBytes{}, remapRecords{};
        for (const auto& [stem, key] : data.mPageImages) {
            const auto* page = assets.at(key.mPath).mPixels;
            if (!page || faces.smoothStem(stem)) continue;
            const auto name = resourceFileName(stem);
            auto number = faces.unicodePage(stem);
            if (name == "notfound") number = FontPageCells;
            if (!number && name != "default8" && name != "ascii_sga" && !faces.mAscii.contains(stem)) continue;
            if (page->mRgba.size() > MaxPixelBytes - pixelBytes)
                return std::unexpected(ContentError{ ContentIssue::Limit, key.mPackIndex, key.mPath, {} });
            pixelBytes += page->mRgba.size();
            auto scanned = detail::scanBitmap(*page, key, number);
            if (!scanned) return std::unexpected(ContentError{ ContentIssue::InvalidPixels, key.mPackIndex, key.mPath, {} });
            data.mBitmaps.emplace(stem, std::move(*scanned));
        }
        for (const auto& [path, asset] : assets) {
            const std::string_view name = path;
            const bool smooth = name.ends_with(".fontdata");
            const auto stem = smooth ? name.substr(0, name.size() - std::string_view(".fontdata").size()) : name;
            if (smooth && !pageSuffix(stem)) continue;
            if (!asset.mFile
                || (!isFontPath(name) && !faces.mTrueType.contains(name) && !(smooth && faces.smoothStem(stem))
                    && !faces.mRemap.contains(name)))
                continue;
            const bool remap = resourceFileName(name) == "remapping.dat";
            if (!smooth && !remap && !trueTypePath(name)) continue;
            const auto bytes = asset.mFile->mBytes;
            const auto error = [&](ContentIssue issue) { return std::unexpected(ContentError{ issue, asset.mPack, path, {} }); };
            if (bytes.size() > MaxFontBytes || bytes.size() > MaxBinaryBytes - binaryBytes) return error(ContentIssue::Limit);
            binaryBytes += bytes.size();
            if (smooth) {
                SmoothPage page{};
                page.mMetricsKey = { path, asset.mPack };
                if (const auto image = data.mPageImages.find(stem); image != data.mPageImages.end()) page.mImage = image->second;
                if (!detail::readSmoothAdvances(bytes, page)) return error(ContentIssue::InvalidFont);
                data.mSmooth.emplace(std::string(stem), std::move(page));
            } else if (remap) {
                constexpr std::size_t MaxStackRemaps{ 1U << 20 };
                if (bytes.size() % detail::RemapRecordBytes) return error(ContentIssue::InvalidFont);
                const auto records = bytes.size() / detail::RemapRecordBytes;
                if (records > detail::MaxRemapRecords || records > MaxStackRemaps - remapRecords)
                    return error(ContentIssue::Limit);
                remapRecords += records;
                GlyphRemap mapping{ asset.mPack, {} };
                if (!detail::readGlyphRemap(bytes, mapping)) return error(ContentIssue::InvalidFont);
                data.mRemaps.emplace(path, std::move(mapping));
            } else {
                data.mFontBytes.emplace(
                    path,
                    FontBinary{
                        asset.mPack, { bytes.begin(), bytes.end() }
                }
                );
            }
        }
        return data;
    }
} // namespace perlin::ui::engine::content
