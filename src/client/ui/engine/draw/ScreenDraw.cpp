#include "client/ui/engine/draw/ScreenDraw.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/draw/BatchVisibility.hpp"
#include "client/ui/engine/draw/DrawBatch.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/controls/EditProjection.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include "client/ui/engine/util/SaturatedLayerSum.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <limits>
#include <span>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine::draw {
    namespace {
        bool animate(UiQuad& quad, UiClip& clip, std::span<const UiAnimationSlot> slots, float time) {
            auto head = std::uint32_t(quad.mAnimation);
            quad.mAnimation = 0;
            constexpr unsigned MaxProperties{ 32 };
            for (unsigned n{}; head && n < MaxProperties; ++n) {
                if (head > slots.size()) return false;
                const auto& slot = slots[head - 1];
                if (!applyUiAnimation(quad, clip, slot, time, std::as_bytes(slots))) return false;
                head = slot.mNext;
            }
            return !head;
        }
    } // namespace
    ScreenDraw::ScreenDraw(UiServices& services, text::FontSystem& fonts, UiBehaviourSwitches switches)
        : mServices(services), mFonts(fonts), mSwitches(switches), mBatch(services.mBackend, switches) {
    }
    DrawStats ScreenDraw::update(
        json::ControlTree& tree, const json::LayoutEngine& layout, const UiFrameInputs& frame, DrawAnimations animations,
        DrawOverrides* overrides
    ) {
        DrawStats stats;
        ++this->mFrameSerial;
        text::FontAccess::update(this->mFonts, frame.mTimeSeconds, frame.mGuiScale);
        const auto fontGeneration = text::FontAccess::generation(this->mFonts);
        this->mDelta = frame.mDeltaSeconds;
        const bool fontsChanged = fontGeneration != this->mFontGeneration;
        this->mFontGeneration = fontGeneration;
        const bool timeChanged = this->mTime != frame.mTimeSeconds;
        this->mTime = frame.mTimeSeconds;
        const bool gpu = this->mBatch.gpuAnimation();
        constexpr auto MaxSlots = std::numeric_limits<std::uint16_t>::max();
        if (animations.mSlots.size() > MaxSlots) animations.mSlots = {};
        const bool slotsChanged =
            this->mSlots.size() != animations.mSlots.size()
            || (!animations.mSlots.empty()
                && std::memcmp(this->mSlots.data(), animations.mSlots.data(), animations.mSlots.size_bytes()) != 0);
        if (slotsChanged) this->mSlots.assign(animations.mSlots.begin(), animations.mSlots.end());
        const bool structure = tree.generation() != this->mGeneration || tree.capacity() != this->mControls.size();
        this->mGeneration = tree.generation();
        this->mControls.resize(tree.capacity());
        bool dirty = structure;
        bool dynamic{};
        bool animatedText{};
        auto head = [&](json::ControlIndex i) -> std::uint16_t {
            return i < animations.mHeads.size() ? animations.mHeads[i] : 0;
        };
        for (json::ControlIndex i{}; i < this->mControls.size(); ++i) {
            auto& c = this->mControls[i];
            if (!tree.alive(i)) {
                if (c.mIdentity) {
                    this->mCachedCount -= c.mPieces.size();
                    c = {};
                }
                continue;
            }
            auto& n = tree.node(i);
            if (!this->mBatch.ready() && c.mSpriteNotification && c.mSpriteNotification + 1 == this->mFrameSerial && c.mVisible)
                c.mSpriteNotification = this->mFrameSerial;

            if (c.mVisible && !c.mPending && !c.mSpritePath.empty()) {
                const auto info = this->mServices.mAssets.texture(c.mSpritePath);
                n.mDrawDirty |= c.mSourceDescription != SpriteDescription{ info.mHandle, info.mSize, info.mStatus };
            }
            const bool label = n.mType == json::ControlType::Label || n.mType == json::ControlType::LabelCycler
                               || n.mType == json::ControlType::Custom;
            dirty |= n.mDrawDirty || n.mIdentity != c.mIdentity || c.mPending || (fontsChanged && label);
            animatedText |= c.mVisible && c.mAnimated;
            dynamic |= c.mHead != head(i) || (!gpu && head(i) && (timeChanged || slotsChanged));
        }
        if (!dirty && this->mDelta > 0) {
            if (animatedText)
                dirty = true;
            else
                for (const auto id : this->mOrder)
                    for (const auto& item : this->mControls[id].mItems)
                        text::FontAccess::queue(this->mFonts, item.mFont, this->mDelta, this->mSwitches.mObfuscationInterval);
        }
        if (!dirty && !dynamic && !slotsChanged && this->mBatch.ready()) return stats;
        std::vector<json::ControlIndex> order;
        if (dirty && tree.alive(tree.root())) {
            std::vector<bool> regenerate(this->mControls.size());
            struct Visit {
                json::ControlIndex mId{};
                float mAlpha{};
                std::int64_t mLayer{};
                bool mVisible{};
                json::ControlIndex mHiddenPlaceholder{ json::NoControl };
                json::ControlIndex mConstrainedText{ json::NoControl };
                UiClip mOwnerClip{};
            };
            std::vector<Visit> pending{
                { tree.root(), 1.f, 0, true }
            };
            while (!pending.empty()) {
                const auto v = pending.back();
                pending.pop_back();
                auto& n = tree.node(v.mId);
                auto& c = this->mControls[v.mId];
                const auto* box = layout.result(v.mId);
                const bool subtree = v.mVisible && v.mHiddenPlaceholder != v.mId && batchSubtree(n, box);
                const bool visible = subtree && batchEntry(*box);
                const float own = overrides ? overrides->alpha(v.mId) : 1.f;
                float inherited = static_cast<float>(n.mAlpha) * own * v.mAlpha;
                if (!std::isfinite(inherited)) inherited = 0;
                const float alpha = std::clamp(inherited, 0.f, 1.f);
                const bool fresh = c.mIdentity != n.mIdentity;
                if (fresh || n.mDrawDirty) {
                    c.mPropagate = controlFlag(n, "propagate_alpha");
                }
                const bool label = n.mType == json::ControlType::Label || n.mType == json::ControlType::LabelCycler
                                   || n.mType == json::ControlType::Custom;
                if (fresh) {
                    c.mSpriteDescription.reset();
                    c.mSourceDescription.reset();
                    c.mSpritePath.clear();
                    c.mSpriteNotification = 0;
                }
                const bool emit =
                    fresh || n.mDrawDirty || c.mPending || c.mVisible != visible || c.mAlpha != alpha || (fontsChanged && label);
                regenerate[v.mId] = emit;
                c.mIdentity = n.mIdentity;
                c.mVisible = visible;
                c.mAlpha = alpha;
                const auto layer = saturatedLayerSum(v.mLayer, n.mLayer);
                c.mChanged |= layer != c.mLayer;
                c.mLayer = layer;
                const auto previousClip = c.mClip;
                c.mClip = {};
                if (box) c.mClip.mBounds = { box->mClip.mOrigin, box->mClip.mOrigin + box->mClip.mSize };
                if (v.mId == v.mConstrainedText) c.mClip = intersectUiClip(c.mClip, v.mOwnerClip);
                c.mChanged |= previousClip.mBounds != c.mClip.mBounds;
                n.mDrawDirty = false;
                order.push_back(v.mId);
                auto hiddenPlaceholder = v.mHiddenPlaceholder;
                auto constrained = v.mConstrainedText;
                auto ownerClip = v.mOwnerClip;
                if (n.mType == json::ControlType::EditBox) {
                    const auto display = n.mBag.find("#edit_display_text");
                    if (display != n.mBag.end() && display->second.string()) {
                        const auto children = json::editChildren(tree, v.mId);
                        if (!display->second.string()->empty() && children.mText != children.mPlaceholder)
                            hiddenPlaceholder = children.mPlaceholder;
                        auto field = tree.property(v.mId, "constrain_to_rect");
                        auto enabled = std::get_if<bool>(field.scalar());
                        if (box && enabled && *enabled) {
                            constrained = children.mText;
                            ownerClip.mBounds = { box->mRect.mOrigin, box->mRect.mOrigin + box->mRect.mSize };
                        }
                    }
                }
                for (auto it = n.mChildren.rbegin(); it != n.mChildren.rend(); ++it)
                    pending.push_back(
                        { *it, c.mPropagate ? inherited : v.mAlpha, c.mLayer, subtree, hiddenPlaceholder, constrained, ownerClip }
                    );
            }
            std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) {
                return this->mControls[a].mLayer < this->mControls[b].mLayer;
            });
            for (auto id : order) {
                auto& control = this->mControls[id];
                bool changed{};
                if (!regenerate[id] && control.mVisible) {
                    for (auto& item : control.mItems) {
                        const auto variant =
                            text::FontAccess::queue(this->mFonts, item.mFont, this->mDelta, this->mSwitches.mObfuscationInterval);
                        changed |= item.mAnimated && item.mVariant != variant;
                        item.mVariant = variant;
                    }
                }
                if (regenerate[id] || changed) {
                    control.mChanged = true;
                    this->emit(tree, id, layout, overrides, !regenerate[id]);
                    ++stats.mEmittedControls;
                }
            }
            for (auto id : order) {
                auto& cache = this->mControls[id];
                const auto available = MaxScreenQuads - this->mCachedCount + cache.mPieces.size();
                if (cache.mRetryCapacity && available >= cache.mRetryCapacity) {
                    cache.mChanged = true;
                    this->emit(tree, id, layout, overrides, true);
                    ++stats.mEmittedControls;
                }
            }
        }
        bool repack{};
        if (dirty) {
            this->mOrder = std::move(order);
            std::size_t first{};
            for (auto id : this->mOrder) {
                auto& n = tree.node(id);
                const auto count = this->mControls[id].mPieces.size();
                if (count != n.mInstanceCount || (count && first != n.mFirstInstance)) repack = true;
                n.mFirstInstance = static_cast<std::uint32_t>(first);
                n.mInstanceCount = static_cast<std::uint32_t>(count);
                first += count;
            }
            repack |= first != this->mPacked.size();
            this->mPacked.resize(first);
        }
        stats.mRepacks = repack;
        bool full = repack || !this->mBatch.ready();
        std::size_t clipCount{};
        std::vector<json::ControlIndex> rewrites;
        std::vector<PassPoint> passes;
        for (auto id : this->mOrder) {
            const auto& n = tree.node(id);
            auto& c = this->mControls[id];
            const bool changed = c.mChanged || c.mHead != head(id) || (!gpu && head(id) && (slotsChanged || timeChanged));
            c.mHead = head(id);
            c.mChanged = false;
            for (auto pass : c.mPasses) {
                pass.mQuad += n.mFirstInstance;
                passes.push_back(pass);
            }
            if (c.mPieces.empty()) continue;
            const auto clipIndex = clipCount < MaxSlots ? static_cast<std::uint16_t>(++clipCount) : 0;
            if (!repack && !changed) continue;
            rewrites.push_back(id);
            UiClip effective = c.mClip;
            for (std::size_t j{}; j < c.mPieces.size(); ++j) {
                auto& p = this->mPacked[n.mFirstInstance + j];
                const auto& next = c.mPieces[j];
                full |= p.mLayer != c.mLayer || p.mMaterial != next.mMaterial || p.mPage != next.mPage
                        || ((p.mQuad.mFlags ^ next.mQuad.mFlags) & BackendTextureBit) != 0;
                p = next;
                p.mLayer = c.mLayer;
                p.mQuad.mAnimation = c.mHead;
                effective = c.mImageClip ? intersectUiClip(c.mClip, *c.mImageClip) : c.mClip;
                if ((!gpu && !animate(p.mQuad, effective, this->mSlots, static_cast<float>(frame.mTimeSeconds))) || !clipIndex)
                    p.mQuad.mRect.z = 0;
                p.mQuad.mClip = static_cast<std::uint16_t>(clipIndex);
            }
            if (clipIndex) {
                if (this->mClips.size() < clipCount) this->mClips.resize(clipCount);
                this->mClips[clipCount - 1] = effective;
            }
        }
        this->mClips.resize(clipCount);
        const auto slots = gpu ? std::span<const UiAnimationSlot>(this->mSlots) : std::span<const UiAnimationSlot>{};
        if (full || passes != this->mPasses) {
            this->mPasses = std::move(passes);
            this->mBatch.write(this->mPacked, this->mClips, slots, this->mPasses);
        } else {
            for (auto id : rewrites) {
                const auto& n = tree.node(id);
                this->mBatch.rewrite(n.mFirstInstance, std::span(this->mPacked).subspan(n.mFirstInstance, n.mInstanceCount));
            }
            this->mBatch.tables(this->mClips, slots);
        }
        return stats;
    }
} // namespace perlin::ui::engine::draw
