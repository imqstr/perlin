#include "client/ui/engine/json/layout/LayoutEngine.hpp"

#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <initializer_list>
#include <optional>
#include <vector>
namespace perlin::ui::engine::json {
    void LayoutEngine::arrange(ControlIndex id, UiRect rect, bool shown) {
        auto& slot = this->mSlots[id];
        rect.mOrigin = { layoutNumber(rect.mOrigin.x), layoutNumber(rect.mOrigin.y) };
        if (slot.mArranged && !slot.mPending && sameRect(slot.mRaw, rect) && slot.mShown == shown) return;
        if (!this->consume()) return;
        ++this->mStats.mArranged;
        slot.mArranged = true;
        slot.mPending = true;
        slot.mRaw = rect;
        slot.mShown = shown;
        this->arrangeChildren(id);
        if (this->mTree.node(id).mType == ControlType::ScrollView) this->updateScrollParts(id);
    }
    std::vector<LayoutEngine::Item>
    LayoutEngine::measureChildren(ControlIndex id, glm::vec2 available, glm::bvec2 blockedParent) {
        const auto& children = this->mTree.node(id).mChildren;
        std::vector<Item> items;
        items.reserve(children.size());
        bool hasSiblingTerms{};
        const auto readsSiblings = [](const Style& st, int a) {
            return st.mSize[a].mRemaining || st.mMin[a].mRemaining || st.mMax[a].mRemaining;
        };
        for (auto c : children) {
            auto& child = this->mSlots[c];
            for (int a{}; a < 2; ++a) {
                if (readsSiblings(child.mStyle, a)) {
                    if (!child.mBlockedSiblings[a]) child.mMeasured = false;
                    child.mBlockedSiblings[a] = true;
                    hasSiblingTerms = true;
                }
                if (child.mStyle.mOffset[a].mRemaining || child.mStyle.mClipOffset[a].mRemaining) hasSiblingTerms = true;
            }
            items.push_back({ c, this->measure(c, available, {}, blockedParent), child.mStyle.mVisible });
        }
        const auto stack = this->mSlots[id].mStyle.mStack;
        if (!hasSiblingTerms) {
            this->allocateFills(items, available, stack, blockedParent);
            return items;
        }
        bool advanced;
        do {
            advanced = false;
            this->allocateFills(items, available, stack, blockedParent);
            glm::vec2 highest{};
            glm::ivec2 pending{};
            for (const auto& item : items) {
                if (!this->consume()) return items;
                const auto& child = this->mSlots[item.mId];
                for (int a{}; a < 2; ++a) {
                    if (child.mStyle.mSize[a].mStartsSibling
                        || !this->mTree.node(item.mId).mComponents.test(static_cast<std::size_t>(ComponentKind::Layout)))
                        continue;
                    if (child.mUnsolved[a]) {
                        ++pending[a];
                        continue;
                    }
                    highest[a] = std::max(highest[a], item.mSize[a]);
                }
            }
            for (auto& item : items) {
                auto& child = this->mSlots[item.mId];
                bool remeasure{};
                for (int a{}; a < 2; ++a) {
                    const bool blocked = pending[a] != 0;
                    const auto maximum = highest[a];
                    if (readsSiblings(child.mStyle, a)
                        && (child.mSiblingMax[a] != maximum || blocked != child.mBlockedSiblings[a]))
                        remeasure = true;
                    child.mSiblingMax[a] = maximum;
                    child.mBlockedSiblings[a] = blocked;
                }
                if (!remeasure) continue;
                const auto before = child.mUnsolved;
                child.mMeasured = false;
                item.mSize = this->measure(item.mId, available, {}, blockedParent);
                advanced |= before != child.mUnsolved;
            }
        } while (advanced && !this->mStats.mLimited);
        return items;
    }
    void LayoutEngine::allocateFills(std::vector<Item>& items, glm::vec2 available, int stack, glm::bvec2 blockedParent) {
        if (stack < 0) return;
        double fixed{};
        int fills{};
        bool waiting{};
        for (const auto& item : items) {
            if (!item.mShown) continue;
            const auto& child = this->mSlots[item.mId];
            if (child.mStyle.mSize[stack].mFill)
                ++fills;
            else {
                fixed += item.mSize[stack];
                waiting |= child.mUnsolved[stack];
            }
        }
        if (!fills) return;
        glm::vec2 shares{};
        shares[stack] = std::max(0.f, layoutNumber((available[stack] - fixed) / fills));
        for (auto& item : items) {
            auto& child = this->mSlots[item.mId];
            if (!item.mShown || !child.mStyle.mSize[stack].mFill) continue;
            if (child.mBlockedFill[stack] != waiting) child.mMeasured = false;
            child.mBlockedFill[stack] = waiting;
            item.mSize = this->measure(item.mId, available, shares, blockedParent);
        }
    }
    void LayoutEngine::inheritSizes(std::vector<Item>& items, glm::vec2 available) {
        glm::vec2 largest{ -LayoutLimit };
        for (const auto& item : items)
            if (this->mTree.node(item.mId).mComponents.test(static_cast<std::size_t>(ComponentKind::Layout)))
                for (int a{}; a < 2; ++a)
                    largest[a] = std::max(largest[a], item.mSize[a]);
        for (auto& item : items) {
            const auto c = item.mId;
            const auto& style = this->mSlots[c].mStyle;
            const auto unresolved = this->mSlots[c].mUnsolved;
            const bool width = style.mInheritedWidth && !unresolved.x;
            const bool height = style.mInheritedHeight && !unresolved.y;
            if (width) item.mSize.x = largest.x;
            if (height) item.mSize.y = largest.y;
            if (width != height) {
                const int dependent = width ? 1 : 0;
                if (unresolved[dependent]) continue;
                const auto& axis = style.mSize[dependent];
                if (dependent ? axis.mSelfX && !axis.mSelfY : axis.mSelfY && !axis.mSelfX) {
                    const auto remaining = this->mSlots[c].mRemaining;
                    const auto value = this->evaluate(style.mSize, c, available, remaining, item.mSize)[dependent];
                    const auto low = this->evaluate(style.mMin, c, available, remaining, item.mSize)[dependent];
                    const auto high = this->evaluate(style.mMax, c, available, remaining, item.mSize)[dependent];
                    item.mSize[dependent] = value > high ? high : std::max(value, low);
                }
            }
        }
    }
    void LayoutEngine::arrangeChildren(ControlIndex id) {
        const auto& node = this->mTree.node(id);
        if (node.mChildren.empty()) return;
        const auto& slot = this->mSlots[id];
        const auto& st = slot.mStyle;
        const auto bounds = slot.mRaw;
        const auto stack = st.mStack;
        const bool grid = node.mType == ControlType::Grid;
        const auto dimensions = slot.mGridDimensions;
        const auto available = grid ? slot.mCell : bounds.mSize;
        auto items = this->measureChildren(id, available, slot.mUnsolved);
        if (this->mStats.mLimited) return;
        if (stack >= 0 && st.mUsePriority && available[stack] > 0) {
            double sum{};
            std::optional<std::size_t> first;
            std::vector<std::size_t> order;
            for (std::size_t i{}; i < items.size(); ++i) {
                const auto& item = items[i];
                if (!this->mSlots[item.mId].mStyle.mIndicator) sum += item.mSize[stack];
                if (!first && sum > available[stack]) first = i;
                order.push_back(i);
            }
            if (first) {
                this->mTree.setBagValue(
                    id, node.mName + "_first_hidden_child_index", DefValue(UiValue(static_cast<std::int64_t>(*first)))
                );
                auto higherPriority = [&](auto a, auto b) {
                    return this->mSlots[items[a].mId].mStyle.mPriority < this->mSlots[items[b].mId].mStyle.mPriority;
                };
                if (order.size() <= 32)
                    std::stable_sort(order.begin(), order.end(), higherPriority);
                else
                    std::sort(order.begin(), order.end(), higherPriority);
            }
            double room = available[stack];
            for (auto i : order) {
                auto& item = items[i];
                const auto& child = this->mSlots[item.mId].mStyle;
                const bool hasLayout =
                    this->mTree.node(item.mId).mComponents.test(static_cast<std::size_t>(ComponentKind::Layout));
                const bool admitted = first ? child.mSize[stack].mFill || child.mPriority <= 0 || item.mSize[stack] <= room
                                            : !child.mIndicator && hasLayout;
                this->mSlots[item.mId].mStackVisible = admitted;
                if (!admitted)
                    this->mTree.setBagValue(item.mId, this->mTree.node(item.mId).mName + "_invisible", DefValue(UiValue(true)));
                item.mShown &= admitted;
                if (item.mShown) room -= item.mSize[stack];
            }
        }
        if (stack >= 0 && st.mUsePriority) {
            if (available[stack] <= 0)
                for (auto& item : items)
                    item.mShown &= this->mSlots[item.mId].mStackVisible;
            this->allocateFills(items, available, stack, slot.mUnsolved);
        }
        this->inheritSizes(items, available);
        float cursor{};
        int ordinal{};
        for (auto& item : items) {
            const auto c = item.mId;
            const auto& style = this->mSlots[c].mStyle;
            auto from = style.mFrom, to = style.mTo, origin = bounds.mOrigin;
            if (grid) {
                glm::ivec2 position;
                const auto axis = std::max(0, st.mFill);
                position[axis] = ordinal % std::max(1, dimensions[axis]);
                position[1 - axis] = ordinal / std::max(1, dimensions[axis]);
                if (style.mPosition.x >= 0) position.x = style.mPosition.x;
                if (style.mPosition.y >= 0) position.y = style.mPosition.y;
                origin += glm::vec2(position) * available;
                if (item.mShown) ++ordinal;
                if (st.mGrowth < 0 && (position.x >= dimensions.x || position.y >= dimensions.y)) item.mShown = false;
            }
            if (stack >= 0) {
                from[stack] = to[stack] = 0.f;
                if (!st.mChildAnchors) {
                    from[1 - stack] = to[1 - stack] = 0.f;
                }
                origin[stack] += cursor;
                if (!this->mTree.node(c).mComponents.test(static_cast<std::size_t>(ComponentKind::Layout)))
                    cursor = 0.f;
                else if (item.mShown)
                    cursor = layoutNumber(cursor + item.mSize[stack]);
            }
            origin += from * available - to * item.mSize + this->offset(c, available, item.mSize);
            this->arrange(c, { origin, item.mSize }, item.mShown);
            if (this->mStats.mLimited) return;
        }
    }
} // namespace perlin::ui::engine::json
