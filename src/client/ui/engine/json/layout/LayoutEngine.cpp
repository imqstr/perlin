#include "client/ui/engine/json/layout/LayoutEngine.hpp"

#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutAxis.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    LayoutEngine::LayoutEngine(ControlTree& tree, UiBehaviourSwitches) : mTree(tree) {
    }
    void LayoutEngine::sync() {
        if (this->mTree.generation() == this->mGeneration && this->mSlots.size() == this->mTree.capacity()) return;
        this->mGeneration = this->mTree.generation();
        this->mSlots.resize(this->mTree.capacity());
        for (ControlIndex i{}; i < this->mSlots.size(); ++i) {
            auto& s = this->mSlots[i];
            const auto lifetime = this->mTree.alive(i) ? this->mTree.node(i).mIdentity : 0;
            if (s.mLifetime != lifetime) {
                s = {};
                s.mLifetime = lifetime;
            }
        }
        this->mStructureValid = true;

        if (!this->mTree.alive(this->mTree.root())) return;
        std::vector<bool> seen(this->mSlots.size());
        std::vector<std::pair<ControlIndex, std::size_t>> path{
            { this->mTree.root(), 1 }
        };
        while (!path.empty()) {
            const auto [id, depth] = path.back();
            path.pop_back();
            if (depth > MaxLayoutDepth || seen[id]) {
                this->mStructureValid = false;
                break;
            }
            seen[id] = true;
            for (auto child : this->mTree.node(id).mChildren) {
                if (!this->mTree.alive(child) || this->mTree.node(child).mParent != id || path.size() >= this->mSlots.size()) {
                    this->mStructureValid = false;
                    return;
                }
                path.emplace_back(child, depth + 1);
            }
        }
    }
    const LayoutResult* LayoutEngine::result(ControlIndex index) const {
        return this->mStructureValid && this->mTree.generation() == this->mGeneration && index < this->mSlots.size()
                       && this->mTree.alive(index) && this->mSlots[index].mProjected
                   ? &this->mSlots[index].mResult
                   : nullptr;
    }
    void LayoutEngine::setDisplayText(ControlIndex index, std::optional<std::string> display) {
        this->sync();
        if (!this->mTree.alive(index) || this->mSlots[index].mDisplayText == display) return;
        this->mSlots[index].mDisplayText = std::move(display);
        this->mTree.node(index).mLayoutDirty = true;
        this->mTree.node(index).mDrawDirty = true;
    }
    void LayoutEngine::setNaturalSize(ControlIndex index, glm::vec2 units) {
        this->sync();
        if (!this->mStructureValid || !this->mTree.alive(index)) return;
        units = layoutSize(units);
        if (this->mSlots[index].mNaturalOverride == units) return;
        this->mSlots[index].mNaturalOverride = units;
        this->mSlots[index].mResult.mNaturalUnavailable = false;
        this->mSlots[index].mNatural = units;
        this->mTree.node(index).mLayoutDirty = true;
    }
    std::optional<glm::vec2> LayoutEngine::animationPair(ControlIndex id, const std::array<LayoutAxis, 2>& pair) const {
        if (!this->result(id)) return {};
        const auto& slot = this->mSlots[id];
        return this->evaluate(pair, id, slot.mAvailable, slot.mRemaining, slot.mRaw.mSize);
    }
    void LayoutEngine::setAnimatedSize(ControlIndex id, std::optional<glm::vec2> size) {
        this->sync();
        if (!this->mStructureValid || !this->mTree.alive(id)) return;
        if (size) size = layoutSize(*size);
        auto& overrideSize = this->mSlots[id].mAnimatedSize;
        if (size == overrideSize) return;
        overrideSize = size;
        this->mTree.node(id).mLayoutDirty = true;
    }
    void LayoutEngine::setClipRect(ControlIndex index, std::optional<UiRect> local) {
        this->sync();
        if (!this->mStructureValid || !this->mTree.alive(index)) return;
        if (local) {
            local->mOrigin = { layoutNumber(local->mOrigin.x), layoutNumber(local->mOrigin.y) };
            local->mSize = layoutSize(local->mSize);
        }
        auto& slot = this->mSlots[index];
        if (slot.mLocalClip.has_value() == local.has_value() && (!local || sameRect(*local, *slot.mLocalClip))) return;
        slot.mLocalClip = local;
        for (auto p = index; this->mTree.alive(p); p = this->mTree.node(p).mParent)
            this->mSlots[p].mPending = true;
    }
    void LayoutEngine::setScrollOffset(ControlIndex index, glm::vec2 units) {
        this->sync();
        if (!this->mStructureValid || !this->mTree.alive(index)) return;
        units = layoutSize(units);
        if (this->mSlots[index].mScrollRequest == units) return;
        this->mSlots[index].mScrollRequest = units;
        this->mTree.node(index).mLayoutDirty = true;
    }
    UiRect LayoutEngine::drawRect(const UiRect& units, bool snap) const {
        UiRect out;
        for (int a{}; a < 2; ++a) {
            auto origin = layoutNumber(static_cast<double>(units.mOrigin[a]) * this->mScale);
            auto length = layoutNumber(static_cast<double>(units.mSize[a]) * this->mScale);
            out.mOrigin[a] = snap ? std::trunc(origin) : origin;
            out.mSize[a] = snap ? std::ceil(length) : length;
        }
        out.mSize = layoutSize(out.mSize);
        return out;
    }
    bool LayoutEngine::consume() {
        constexpr std::size_t MaxWork{ 1U << 21 };
        if (this->mWork >= MaxWork) {
            this->mStats.mLimited = true;
            return false;
        }
        ++this->mWork;
        return true;
    }
    LayoutStats LayoutEngine::layout(const UiFrameInputs& frame) {
        this->mStats = {};
        this->mWork = 0;
        for (unsigned pass{}; pass <= MaxLayoutDepth; ++pass) {
            this->mTree.refreshGridSizes();
            this->layoutPass(frame);
            if (this->mStats.mLimited || !this->mTree.hasPendingGridSizes()) return this->mStats;
        }
        this->mStats.mLimited = true;
        return this->mStats;
    }
    void LayoutEngine::layoutPass(const UiFrameInputs& frame) {
        this->sync();
        if (!this->mStructureValid) {
            this->mStats.mLimited = true;
            return;
        }
        const auto root = this->mTree.root();
        if (!this->mTree.alive(root)) return;
        const auto scale = std::isfinite(frame.mGuiScale) && frame.mGuiScale > 0.f ? frame.mGuiScale : 1.f;
        const UiRect extent{
            {},
            { layoutNumber(frame.mExtent.x / static_cast<double>(scale)),
             layoutNumber(frame.mExtent.y / static_cast<double>(scale)) }
        };
        const bool changed = !sameRect(extent, this->mFrame) || scale != this->mScale;
        this->mScale = scale;
        this->mFrame = extent;
        const auto fontGeneration = this->mFonts ? text::FontAccess::generation(*this->mFonts) : 0;
        const bool fontsChanged = fontGeneration != this->mFontGeneration;
        this->mFontGeneration = fontGeneration;
        for (ControlIndex i{}; i < this->mSlots.size(); ++i) {
            if (!this->mTree.alive(i)) continue;
            auto& n = this->mTree.node(i);
            auto& entry = this->mSlots[i];
            bool boundChanged{};
            if (!entry.mStyle.mDimensionBinding.empty() && entry.mBagVersion != n.mBagVersion) {
                const auto it = n.mBag.find(entry.mStyle.mDimensionBinding);
                boundChanged = entry.mBoundDimensions != (it == n.mBag.end() ? DefValue{} : it->second);
            }
            entry.mBagVersion = n.mBagVersion;
            if (!n.mLayoutDirty && entry.mParsed && !boundChanged && !entry.mRetryAsset && !(fontsChanged && entry.mNeedsNatural))
                continue;
            this->parse(i);
            entry.mParsed = true;
            n.mLayoutDirty = false;
            for (auto p = i; this->mTree.alive(p); p = this->mTree.node(p).mParent) {
                if (this->mSlots[p].mPending && !this->mSlots[p].mMeasured) break;
                this->mSlots[p].mPending = true;
                this->mSlots[p].mMeasured = false;
            }
        }
        if (!changed && !this->mSlots[root].mPending) return;
        const auto size = this->measure(root, extent.mSize, {});
        const auto& style = this->mSlots[root].mStyle;
        auto origin = extent.mOrigin + style.mFrom * extent.mSize - style.mTo * size + this->offset(root, extent.mSize, size);
        this->arrange(root, { origin, size }, style.mVisible);
        this->project(root, {}, extent, true);
        if (this->mStats.mLimited) {
            for (auto& slot : this->mSlots) {
                slot.mProjected = false;
                slot.mArranged = false;
                slot.mPending = false;
                slot.mParsed = false;
                slot.mMeasured = false;
            }
        }
    }
    glm::vec2
    LayoutEngine::evaluate(const Pair& pair, ControlIndex id, glm::vec2 available, glm::vec2 remaining, glm::vec2 self) const {
        const auto& s = this->mSlots[id];
        glm::vec2 result;
        for (int a{}; a < 2; ++a) {
            const auto& t = pair[a];
            double sum{};
            for (double term : { t.mUnits,
                                 t.mParent * available[a],
                                 t.mChildSum * s.mChildSum[a],
                                 t.mChildMax * s.mChildMax[a],
                                 t.mRemaining * s.mSiblingMax[a],
                                 t.mFill * remaining[a],
                                 t.mSelfX * self.x,
                                 t.mSelfY * self.y,
                                 t.mNatural * s.mNatural[a] })
                if (std::isfinite(term)) sum += term;
            result[a] = layoutNumber(sum);
        }
        return result;
    }
    glm::vec2 LayoutEngine::measure(ControlIndex id, glm::vec2 available, glm::vec2 remaining, glm::bvec2 blockedParent) {
        auto& slot = this->mSlots[id];
        if (slot.mMeasured && slot.mAvailable == available && slot.mRemaining == remaining
            && slot.mBlockedParent == blockedParent)
            return slot.mSize;
        if (!this->consume()) return {};
        if (!this->mTree.node(id).mComponents.test(static_cast<std::size_t>(ComponentKind::Layout))) {
            slot.mUnsolved = {};
            slot.mMeasured = true;
            slot.mSize = {};
            return {};
        }
        ++this->mStats.mMeasured;
        const auto& st = slot.mStyle;
        const auto type = this->mTree.node(id).mType;
        const bool label = type == ControlType::Label || type == ControlType::LabelCycler;
        const bool wrappedLabel = label && !st.mSize[0].mNatural && st.mSize[1].mNatural;
        if (slot.mNeedsNatural && !wrappedLabel) this->natural(id, available);
        slot.mChildSum = {};
        slot.mChildMax = {};
        glm::vec2 basis = this->evaluate(st.mSize, id, available, remaining, {});
        bool content{};
        glm::bvec2 needsChildren{}, waitingOnChild{};
        for (int a{}; a < 2; ++a) {
            for (const Pair* p : { &st.mSize, &st.mMin, &st.mMax, &st.mOffset, &st.mClipOffset })
                if ((*p)[a].mChildSum || (*p)[a].mChildMax) {
                    content = true;
                    break;
                }
            for (const Pair* p : { &st.mSize, &st.mMin, &st.mMax })
                needsChildren[a] |= ((*p)[a].mChildMax || (*p)[a].mChildSum) && !st.mTemplate;
            if (needsChildren[a]) basis[a] = 0.f;
        }
        if (content) {
            auto items = this->measureChildren(id, layoutSize(basis), needsChildren);
            this->inheritSizes(items, layoutSize(basis));
            for (const auto& item : items) {
                slot.mChildSum = layoutPoint(slot.mChildSum + item.mSize);
                for (int a{}; a < 2; ++a) {
                    waitingOnChild[a] |= this->mSlots[item.mId].mUnsolved[a];
                    slot.mChildMax[a] = std::max(slot.mChildMax[a], item.mSize[a]);
                }
            }
            if (this->mStats.mLimited) return {};
        }
        const bool sprite = type == ControlType::Image || type == ControlType::ImageCycler;
        auto rules = st.mSize;
        const int aspectAxis = sprite && bool(rules[0].mNatural) != bool(rules[1].mNatural) ? (rules[0].mNatural ? 0 : 1) : -1;
        if (aspectAxis != slot.mSpriteAspectAxis) slot.mSpriteAspectSize.reset();
        slot.mSpriteAspectAxis = aspectAxis;
        for (int a{}; a < 2; ++a) {
            if (!sprite || !rules[a].mNatural || st.mSize[1 - a].mNatural) continue;
            rules[a] = {};
            if (slot.mSpriteAspectSize) {
                rules[a].mUnits = *slot.mSpriteAspectSize;
            } else if (slot.mNatural[1 - a] > 0.f) {
                const double ratio = slot.mNatural[a] / slot.mNatural[1 - a];
                if (a)
                    rules[a].mSelfX = ratio;
                else
                    rules[a].mSelfY = ratio;
            }
        }
        auto size = slot.mArranged ? slot.mRaw.mSize : glm::vec2{};
        std::array<bool, 2> solved{};
        for (int sweep{}; sweep < 2; ++sweep) {
            for (int a{}; a < 2; ++a) {
                if (solved[a]) continue;
                const auto waits = [&](const LayoutAxis& t) {
                    return (t.mFill && slot.mBlockedFill[a]) || (t.mRemaining && slot.mBlockedSiblings[a])
                           || (t.mSelfX && !solved[0]) || (t.mSelfY && !solved[1])
                           || (blockedParent[a]
                               && (t.mParent
                                   || (t.mNatural && !sprite && type != ControlType::Label && type != ControlType::LabelCycler)))
                           || (waitingOnChild[a] && (t.mChildMax || t.mChildSum) && !st.mTemplate);
                };
                if (waits(rules[a]) || waits(st.mMin[a]) || waits(st.mMax[a])) continue;
                if (wrappedLabel && a == 1) {
                    if (!solved[0]) continue;
                    this->natural(id, available, size.x);
                }
                const auto v = this->evaluate(rules, id, available, remaining, size)[a];
                if (a == aspectAxis && !slot.mResult.mNaturalUnavailable && !slot.mSpriteAspectSize) slot.mSpriteAspectSize = v;
                const auto lo = this->evaluate(st.mMin, id, available, remaining, size)[a];
                const auto hi = this->evaluate(st.mMax, id, available, remaining, size)[a];
                size[a] = v > hi ? hi : std::max(v, lo);
                solved[a] = true;
            }
        }
        if (!solved[0] || !solved[1]) ++this->mStats.mSingular;
        if (type == ControlType::Grid) {
            auto dims = glm::ivec2{ std::max(0, st.mGrid.x), std::max(0, st.mGrid.y) };
            slot.mCell = { size.x / std::max(1, dims.x), size.y / std::max(1, dims.y) };
            const auto& children = this->mTree.node(id).mChildren;
            if (st.mTemplate && !children.empty()) {
                auto templateId = children.front();
                for (auto child : children)
                    if (this->mTree.node(child).mCollectionIndex >= 0) {
                        templateId = child;
                        break;
                    }
                slot.mCell = this->measure(templateId, available, {});
            }
            if (st.mTemplate) {
                const auto typed = this->evaluate(st.mTemplateSize, id, available, {}, slot.mCell);
                for (int a{}; a < 2; ++a) {
                    const auto& rule = st.mTemplateSize[a];
                    if (!rule.mNatural && !rule.mChildSum && !rule.mChildMax && !rule.mRemaining && !rule.mSelfX && !rule.mSelfY)
                        slot.mCell[a] = std::max(0.f, typed[a]);
                }
            }
            if (st.mFill >= 0) {
                int axis = st.mFill, cross = 1 - axis;
                dims[axis] = slot.mCell[axis] > 0.f
                                 ? std::max(1, static_cast<int>(std::clamp(size[axis] / slot.mCell[axis], 0.f, LayoutLimit)))
                                 : 1;
                dims[cross] = st.mGrowth < 0 ? 1 : std::max(axis == 0 ? 1 : 0, (st.mMaximumItems + dims[axis] - 1) / dims[axis]);
                if (st.mGrowth < 0 && st.mTemplate) this->mTree.setGridFitCount(id, static_cast<std::size_t>(dims[axis]));
            }
            slot.mGridDimensions = dims;
            for (int a{}; a < 2; ++a)
                if (const double factor = rules[a].mNatural + rules[a].mChildSum; st.mTemplate && factor > 0.) {
                    const auto value = layoutNumber(slot.mCell[a] * dims[a] * factor);
                    const auto low = this->evaluate(st.mMin, id, available, remaining, size)[a];
                    const auto high = this->evaluate(st.mMax, id, available, remaining, size)[a];
                    size[a] = value > high ? high : std::max(value, low);
                }
        }
        slot.mUnsolved = { !solved[0], !solved[1] };
        slot.mBlockedParent = blockedParent;
        slot.mMeasured = true;
        slot.mAvailable = available;
        slot.mRemaining = remaining;
        slot.mSize = size;
        return size;
    }
    glm::vec2 LayoutEngine::offset(ControlIndex id, glm::vec2 available, glm::vec2 size) const {
        const auto& st = this->mSlots[id].mStyle;
        auto value = this->evaluate(st.mOffset, id, available, available, size);
        if (st.mAnchoredOffset)
            for (int a{}; a < 2; ++a)
                if (st.mFrom[a] != .5f)
                    value[a] = (st.mFrom[a] == 1.f ? -1.f : 1.f) * this->mSlots[id].mAnchorFraction[a] * available[a];
        return value;
    }
} // namespace perlin::ui::engine::json
