#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/draw/GeometryContext.hpp"
#include "client/ui/engine/draw/ScreenDraw.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/controls/EditProjection.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LabelLayout.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/packing.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>
namespace perlin::ui::engine::draw {
    namespace {
        float insertionX(const text::EditLine& line, std::size_t byte) {
            auto it = std::ranges::upper_bound(line.mStops, byte, {}, &text::InsertionStop::mByte);
            return it == line.mStops.begin() ? it->mX : (it - 1)->mX;
        }
        void editLabel(
            GeometryContext& context, const text::TextLayout& text, const json::EditProjection& edit, const UiRect& rect,
            std::uint32_t color, float width, std::uint32_t selectionColor
        ) {
            const auto low = std::min(edit.mCaret, edit.mAnchor);
            const auto high = std::max(edit.mCaret, edit.mAnchor);
            UiRect caret{};
            width = std::min(width, rect.mSize.x);
            for (std::size_t i{}; i < text.mEditLines.size(); ++i) {
                const auto& line = text.mEditLines[i];
                const auto begin = line.mStops.front().mByte;
                const bool last = i + 1 == text.mEditLines.size();
                const auto end = last ? edit.mDisplay.size() : text.mEditLines[i + 1].mStops.front().mByte;
                if (high > low && low < end && high > begin) {
                    const auto x = insertionX(line, std::max(low, begin));
                    const auto right = insertionX(line, std::min(high, end));
                    context.drawRect(
                        {
                            rect.mOrigin + glm::vec2{ x, line.mY },
                              { std::max(width, right - x), line.mHeight }
                    },
                        selectionColor
                    );
                }
                if (edit.mCaret >= begin && (edit.mCaret < end || last)) {
                    const auto x = std::clamp(insertionX(line, edit.mCaret), 0.F, rect.mSize.x - width);
                    caret = {
                        rect.mOrigin + glm::vec2{ x,     line.mY      },
                          { width, line.mHeight }
                    };
                }
            }
            context.glyphs(text, rect.mOrigin);
            if (caret.mSize.x > 0 && caret.mSize.y > 0) context.drawRect(caret, color);
        }
        float quantity(const json::DefValue& v, float fallback) {
            if (auto d = std::get_if<double>(v.scalar()); d && std::isfinite(*d) && std::abs(*d) <= 1.e8)
                return static_cast<float>(*d);
            if (auto i = std::get_if<std::int64_t>(v.scalar()))
                return static_cast<float>(std::clamp<std::int64_t>(*i, -100000000, 100000000));
            return fallback;
        }
        bool flag(const json::DefValue& v, bool fallback = false) {
            auto b = std::get_if<bool>(v.scalar());
            return b ? *b : fallback;
        }
        glm::vec4 channels(const json::DefValue& v, glm::vec4 fallback) {
            if (auto a = v.array()) {
                for (std::size_t i{}; i < std::min<std::size_t>(4, a->size()); ++i)
                    fallback[static_cast<int>(i)] = quantity((*a)[i], fallback[static_cast<int>(i)]);
                return fallback;
            }
            return v.scalar() ? glm::vec4(quantity(v, fallback.x)) : fallback;
        }
        void imageControl(
            GeometryContext& ctx, const json::ControlTree& tree, json::ControlIndex id, const UiTextureInfo& info, UiRect rect,
            std::uint32_t color, std::size_t limit, bool sourceTexels
        ) {
            auto field = [&](std::string_view k) { return tree.property(id, k); };
            const glm::vec2 dimensions{ info.mSize };
            const glm::vec2 size = info.mNineSlice && info.mNineSlice->mBaseSize.x > 0 && info.mNineSlice->mBaseSize.y > 0
                                       ? info.mNineSlice->mBaseSize
                                       : dimensions;
            if (!(size.x > 0 && size.y > 0 && rect.mSize.x > 0 && rect.mSize.y > 0)) return;
            const glm::vec2 uvOrigin = channels(field("uv"), {});
            const glm::vec2 uvSize = channels(field("uv_size"), { size - uvOrigin, 0, 0 });
            glm::vec4 uv{ uvOrigin / size, uvSize / size };
            glm::vec2 extent = glm::abs(uvSize);
            if (!(extent.x > 0 && extent.y > 0)) return;
            if (flag(field("keep_ratio"), true)) {
                const auto scales = rect.mSize / extent;
                const auto fit = extent * std::min(scales.x, scales.y);
                rect.mOrigin += (rect.mSize - fit) * .5f;
                rect.mSize = fit;
            }
            auto direction = field("clip_direction");
            if (direction.string()) {
                const auto& d = *direction.string();
                float ratio = quantity(field("clip_ratio"), 0.f);
                glm::vec2 removed{}, offset{};
                const auto removedFraction = [&](int axis) {
                    const float unitCount = sourceTexels ? extent[axis] : rect.mSize[axis];
                    return flag(field("clip_pixelperfect"), true) ? std::floor(unitCount * ratio) / unitCount : ratio;
                };
                if (d == "center") {
                    removed = { removedFraction(0), removedFraction(1) };
                    offset = .5f * removed;
                } else if (d == "left" || d == "right" || d == "up" || d == "down") {
                    int axis = d == "left" || d == "right" ? 0 : 1;
                    removed[axis] = removedFraction(axis);
                    if (d == "right" || d == "down") offset[axis] = removed[axis];
                }
                rect.mOrigin += rect.mSize * offset;
                rect.mSize *= glm::vec2(1) - removed;
                uv = glm::vec4(glm::vec2(uv) + glm::vec2(uv.z, uv.w) * offset, glm::vec2(uv.z, uv.w) * (glm::vec2(1) - removed));
                extent *= glm::vec2(1) - removed;
                if (!(extent.x > 0 && extent.y > 0 && rect.mSize.x > 0 && rect.mSize.y > 0)) return;
            }
            auto slice = info.mNineSlice;
            auto margins = field("nineslice_size");
            if (!margins.isNull()) {
                auto m = channels(margins, {});
                slice = NineSlice{ m, extent };
            }
            if (slice) {
                if (!(slice->mBaseSize.x > 0 && slice->mBaseSize.y > 0)) slice->mBaseSize = extent;
                ctx.imageSlices(info.mHandle, rect, uv, *slice, color);
            } else {
                auto tiled = field("tiled");
                const bool both = flag(tiled);
                const bool x = both || (tiled.string() && *tiled.string() == "x");
                const bool y = both || (tiled.string() && *tiled.string() == "y");
                const glm::vec2 scale = channels(field("tiled_scale"), glm::vec4(1));
                const glm::vec2 tile{ x ? extent.x * scale.x : rect.mSize.x, y ? extent.y * scale.y : rect.mSize.y };
                if (!(tile.x > 0 && tile.y > 0)) return;
                const double columns = std::ceil(double(rect.mSize.x) / tile.x), rows = std::ceil(double(rect.mSize.y) / tile.y);
                if (columns * rows > static_cast<double>(limit)) {
                    if (columns * rows <= static_cast<double>(MaxScreenQuads))
                        ctx.mRetryCapacity = static_cast<std::size_t>(columns * rows);
                    return;
                }
                for (unsigned j{}; j < static_cast<unsigned>(rows); ++j)
                    for (unsigned i{}; i < static_cast<unsigned>(columns); ++i) {
                        const glm::vec2 pos = glm::vec2(i, j) * tile;
                        const auto visible = glm::min(tile, rect.mSize - pos);
                        ctx.drawImage(
                            info.mHandle,
                            { rect.mOrigin + pos, visible },
                            { glm::vec2(uv), glm::vec2(uv.z, uv.w) * (visible / tile) },
                            color
                        );
                    }
            }
            if (flag(field("grayscale")))
                for (auto& p : ctx.mPieces)
                    p.mQuad.mFlags |= GrayscaleBit;
        }
    } // namespace
    void ScreenDraw::emit(
        json::ControlTree& tree, json::ControlIndex id, const json::LayoutEngine& layout, DrawOverrides* overrides, bool replay
    ) {
        auto& cache = this->mControls[id];
        this->mCachedCount -= cache.mPieces.size();
        const auto limit = MaxScreenQuads - this->mCachedCount;
        GeometryContext context(this->mServices, this->mFonts, this->mSwitches, limit);
        context.mItems = &cache.mItems;
        context.mReplay = replay;
        context.mFrameDelta = this->mDelta;
        cache.mPending = false;
        cache.mSpritePath.clear();
        cache.mImageClip.reset();
        auto field = [&](std::string_view key) { return tree.property(id, key); };
        if (cache.mVisible) {
            auto rect = layout.result(id)->mRect;
            const auto controlType = tree.node(id).mType;
            if (flag(
                    field("pixel_perfect"),
                    controlType == json::ControlType::Image || controlType == json::ControlType::ImageCycler
                )) {
                rect = layout.drawRect(rect, true);
                rect.mOrigin /= layout.guiScale();
                rect.mSize /= layout.guiScale();
            }
            auto tint = channels(field("color"), glm::vec4(1.f));
            const auto color = glm::packUnorm4x8(tint);
            const auto type = tree.node(id).mType;
            if (type == json::ControlType::Image || type == json::ControlType::ImageCycler) {
                auto path = field("texture");
                if (path.string()) {
                    auto info = this->mServices.mAssets.texture(*path.string());
                    cache.mSpritePath = *path.string();
                    cache.mSourceDescription = SpriteDescription{ info.mHandle, info.mSize, info.mStatus };
                    const bool placeholder = info.mStatus == UiAssetStatus::Missing && info.mSize.x && info.mSize.y;
                    cache.mPending =
                        info.mStatus == UiAssetStatus::Pending || (info.mStatus == UiAssetStatus::Missing && !placeholder);
                    if (!overrides || overrides->image(id, info, rect)) {
                        const SpriteDescription description{ info.mHandle, info.mSize, info.mStatus };
                        if (cache.mSpriteDescription != description) {
                            cache.mSpriteDescription = description;
                            if (placeholder
                                || (info.mStatus == UiAssetStatus::Ready && info.mSize.x && info.mSize.y
                                    && flag(field("allow_debug_missing_texture"), true)))
                                cache.mSpriteNotification = this->mFrameSerial;
                        }
                        if (info.mStatus == UiAssetStatus::Ready || placeholder)
                            imageControl(context, tree, id, info, rect, color, limit, this->mSwitches.mCropInSourceTexels);
                    }
                }
            } else if (type == json::ControlType::Label || type == json::ControlType::LabelCycler) {
                auto display = overrides ? overrides->label(id) : std::nullopt;
                if (overrides) rect = overrides->placement(id, rect);
                const auto& text = json::labelLayout(tree, id, this->mFonts, rect.mSize.x, rect.mSize.y, color, display);
                const auto edit = json::editProjection(tree, id);
                if (edit && !edit->mPlaceholder) {
                    cache.mImageClip = UiClip{
                        { rect.mOrigin, rect.mOrigin + rect.mSize }
                    };
                }
                if (edit && edit->mSelected && !edit->mPlaceholder)
                    editLabel(
                        context,
                        text,
                        *edit,
                        rect,
                        color,
                        this->mSwitches.mEditCaretDevicePixel ? 1.F / layout.guiScale() : 1.F,
                        this->mSwitches.mEditSelectionColor
                    );
                else
                    context.glyphs(text, rect.mOrigin);
            } else if (type == json::ControlType::Custom && overrides) {
                overrides->custom(id, context, rect);
            }
        }
        for (auto& piece : context.mPieces) {
            multiplyUiOpacity(piece.mQuad, cache.mAlpha);
        }
        this->mCachedCount += context.mPieces.size();
        cache.mPieces = std::move(context.mPieces);
        cache.mPasses = std::move(context.mPasses);
        cache.mItems.resize(std::min(cache.mItems.size(), context.mItemCount));
        cache.mAnimated = context.mAnimated;
        cache.mRetryCapacity = context.mRetryCapacity;
    }
} // namespace perlin::ui::engine::draw
