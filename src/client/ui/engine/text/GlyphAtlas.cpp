#include "client/ui/engine/text/GlyphAtlas.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include <algorithm>
#include <stb_truetype.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace perlin::ui::engine::text {
    namespace {
        constexpr unsigned PageExtent{ 256 }, WarmJobLimit{ 96 }, WarmGlyphLimit{ 4096 }, MaxPending{ 128 }, MaxGlyphs{ 8192 };
        constexpr float EmUnits{ 8.F };
    } // namespace
    std::byte encodeFontDistance(float distance) {
        return static_cast<std::byte>(std::clamp(256.F * (std::isfinite(distance) ? distance : 0.F), 0.F, 255.F));
    }
    GlyphAtlas::GlyphAtlas(IUiJobs& jobs, IUiRenderBackend& backend) : mJobs(jobs), mBackend(backend) {
    }
    GlyphAtlas::~GlyphAtlas() {
        this->clear();
    }
    void GlyphAtlas::clear() {
        for (auto& job : this->mPending)
            job.mRetired = true;
        for (const auto& [size, array] : this->mArrays)
            this->mBackend.destroy(array.mId);
        this->mArrays.clear();
        this->mCache.clear();
    }
    std::optional<AtlasGlyph> GlyphAtlas::request(
        std::shared_ptr<const content::FontData> fonts, const content::FontBinary& binary, char32_t code, float size, GlyphUse use
    ) {
        const unsigned bucket = size <= .5F ? 16U : size <= 1.F ? 32U : 64U;
        Key key{ &binary, code, bucket };
        if (auto it = this->mCache.find(key); it != this->mCache.end()) {
            if (!it->second && use == GlyphUse::Demand) {
                for (auto& job : this->mPending)
                    if (!job.mRetired && job.mKey == key) {
                        job.mUse = GlyphUse::Demand;
                        break;
                    }
            }
            return it->second;
        }
        if (this->mPending.size() >= MaxPending || this->mCache.size() >= MaxGlyphs) return {};
        this->mCache.emplace(key, std::nullopt);
        auto result = std::make_shared<Result>();
        auto handle = this->mJobs.submit([fonts = std::move(fonts), ptr = &binary, result, code, bucket] {
            // The owning font snapshot outlives its byte span in retired jobs.
            static_cast<void>(fonts);
            GlyphAtlas::generate(*result, *ptr, code, bucket);
        });
        this->mPending.push_back({ handle, std::move(result), key, false, use });
        return {};
    }
    void GlyphAtlas::generate(Result& result, const content::FontBinary& binary, char32_t code, unsigned bucket) {
        constexpr std::size_t MaxBytes{ 64U << 20 };
        if (binary.mBytes.empty() || binary.mBytes.size() > MaxBytes) return;
        const auto* data = reinterpret_cast<const unsigned char*>(binary.mBytes.data());
        const int offset = stbtt_GetFontOffsetForIndex(data, 0);
        if (offset < 0) return;
        stbtt_fontinfo info{};
        if (!stbtt_InitFont(&info, data, offset)) return;
        int ascent{}, descent{}, lineGap{};
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        const float height = static_cast<float>(ascent - descent);
        if (!std::isfinite(height) || height <= 0) return;
        const int glyph = stbtt_FindGlyphIndex(&info, static_cast<int>(code));
        int advance{}, bearing{};
        stbtt_GetGlyphHMetrics(&info, glyph, &advance, &bearing);
        const float unitsPerEm = static_cast<float>(stbtt_ScaleForMappingEmToPixels(&info, 1.F) > 0.F
                                            ? 1.F / stbtt_ScaleForMappingEmToPixels(&info, 1.F)
                                            : 1000.F);
        result.mGlyph.mAdvance = static_cast<float>(advance) / unitsPerEm * EmUnits;
        if (!std::isfinite(result.mGlyph.mAdvance) || std::abs(result.mGlyph.mAdvance) > 16) return;
        constexpr int Cell{ 64 };
        const float scale = static_cast<float>(Cell - 1) / height;
        if (glyph == 0) {
            result.mGlyph.mRect = { 0, 0, EmUnits, EmUnits };
            result.mValid = true;
            return;
        }
        int x0{}, y0{}, x1{}, y1{};
        stbtt_GetGlyphBitmapBoxSubpixel(&info, glyph, scale, scale, 0.F, 0.F, &x0, &y0, &x1, &y1);
        const int width = x1 - x0, rows = y1 - y0;
        if (width < 0 || rows < 0 || width > Cell || rows > Cell) return;
        std::vector<unsigned char> coverage;
        if (width > 0 && rows > 0) {
            coverage.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(rows), 0);
            stbtt_MakeGlyphBitmapSubpixel(
                &info, coverage.data(), width, rows, width, scale, scale, 0.F, 0.F, glyph
            );
        }
        // The cell spans the ascender-to-descender band, matching authored bitmap
        // pages and the MSDF generator this atlas replaced. Rows are flipped so
        // texel row zero is the top of the cell.
        const int top = static_cast<int>(std::lround(static_cast<float>(ascent) * scale));
        result.mSize = { Cell, Cell };
        result.mBucket = bucket;
        result.mPixels.assign(static_cast<std::size_t>(Cell) * Cell * 4, std::byte{});
        for (int row = 0; row < rows; ++row) {
            const int y = top + y0 + row;
            if (y < 0 || y >= Cell) continue;
            for (int column = 0; column < width; ++column) {
                const int x = x0 + column;
                if (x < 0 || x >= Cell) continue;
                const auto value = coverage[static_cast<std::size_t>(row) * static_cast<std::size_t>(width)
                                           + static_cast<std::size_t>(column)];
                auto& texel = result.mPixels[(static_cast<std::size_t>(y) * Cell + x) * 4];
                if (value == 0) continue;
                // Premultiplied white: coverage is both the alpha and the RGB ink,
                // so the backend's straight tint multiply yields ink * alpha.
                texel = static_cast<std::byte>(value);
                result.mPixels[(static_cast<std::size_t>(y) * Cell + x) * 4 + 1] = static_cast<std::byte>(value);
                result.mPixels[(static_cast<std::size_t>(y) * Cell + x) * 4 + 2] = static_cast<std::byte>(value);
                result.mPixels[(static_cast<std::size_t>(y) * Cell + x) * 4 + 3] = static_cast<std::byte>(value);
            }
        }
        result.mGlyph.mRect = { 0, 0, EmUnits, EmUnits };
        result.mValid = true;
    }
    bool GlyphAtlas::upload(Result& result, GlyphUse use) {
        if (result.mPixels.empty()) return true;
        const auto w = result.mSize.x, h = result.mSize.y;
        auto array = this->mArrays.find(result.mBucket);
        if (array == this->mArrays.end()) {
            auto id = this->mBackend.createTextureArray(
                {
                    { PageExtent, PageExtent },
                    AtlasSlices
            }
            );
            if (id == UiTextureId{}) return false;
            array = this->mArrays.emplace(result.mBucket, AtlasArray{ id, {} }).first;
        }
        auto& atlas = array->second;
        constexpr unsigned WarmSlices{ 8 };
        const auto limit = use == GlyphUse::Warmup ? WarmSlices : AtlasSlices;
        for (unsigned slice{}; slice < limit; ++slice) {
            auto& shelf = atlas.mShelves[slice];
            if (shelf.mX + w > PageExtent) {
                shelf.mX = 0;
                shelf.mY += shelf.mRow;
                shelf.mRow = 0;
            }
            if (shelf.mY + h > PageExtent) continue;
            this->mBackend.writeTexture(
                atlas.mId,
                slice,
                {
                    { shelf.mX, shelf.mY },
                    result.mSize
            },
                result.mPixels
            );
            result.mGlyph.mTexture = static_cast<std::uint32_t>(atlas.mId) + slice;
            result.mGlyph.mUv = glm::vec4{ shelf.mX, shelf.mY, w, h } / static_cast<float>(PageExtent);
            shelf.mX += w;
            shelf.mRow = std::max(shelf.mRow, h);
            return true;
        }
        if (use == GlyphUse::Warmup) atlas.mWarmFull = true;
        return false;
    }
    std::optional<std::uint32_t> GlyphAtlas::texturePage(std::uint32_t word) const {
        for (const auto& [size, array] : this->mArrays) {
            auto base = static_cast<std::uint32_t>(array.mId);
            if (word >= base && word - base < AtlasSlices) return base;
        }
        return {};
    }
    bool GlyphAtlas::hasWarmCapacity() const {
        constexpr unsigned NormalBucket{ 32 };
        auto atlas = this->mArrays.find(NormalBucket);
        if (atlas != this->mArrays.end() && atlas->second.mWarmFull) return false;
        return this->mPending.size() < WarmJobLimit && this->mCache.size() < WarmGlyphLimit;
    }
    bool GlyphAtlas::collect() {
        bool changed{};
        std::erase_if(this->mPending, [&](const Job& job) {
            if (!this->mJobs.done(job.mHandle)) return false;
            changed |= !job.mRetired;
            if (!job.mRetired && job.mResult->mValid) {
                if (this->upload(*job.mResult, job.mUse))
                    this->mCache.at(job.mKey) = job.mResult->mGlyph;
                else if (job.mUse == GlyphUse::Warmup)
                    this->mCache.erase(job.mKey);
            }
            return true;
        });
        return changed;
    }
} // namespace perlin::ui::engine::text
