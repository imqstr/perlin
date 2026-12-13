#include "client/ui/engine/json/layout/LayoutEngine.hpp"

#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include <algorithm>
#include <glm/vec2.hpp>
#include <vector>
namespace perlin::ui::engine::json {
    void LayoutEngine::updateScrollParts(ControlIndex id) {
        auto& owner = this->mSlots[id];
        const auto& style = owner.mStyle;
        auto port = id, content = NoControl;
        auto pending = this->mTree.node(id).mChildren;

        while (!pending.empty()) {
            if (!this->consume()) return;
            auto c = pending.back();
            pending.pop_back();
            const auto& n = this->mTree.node(c);
            const auto& b = this->mSlots[c];
            if (!b.mShown) continue;
            if (!style.mViewport.empty() && n.mName == style.mViewport) port = c;
            if (!style.mContent.empty() && n.mName == style.mContent) content = c;

            if (n.mType != ControlType::ScrollView) pending.insert(pending.end(), n.mChildren.rbegin(), n.mChildren.rend());
        }
        const auto viewport = this->mSlots[port].mRaw;
        const auto boundsRoot = content == NoControl ? port : content;
        const auto& bounds = this->mSlots[boundsRoot].mRaw;
        glm::vec2 end = bounds.mOrigin + bounds.mSize;
        pending = this->mTree.node(boundsRoot).mChildren;
        while (!pending.empty()) {
            if (!this->consume()) return;
            const auto c = pending.back();
            pending.pop_back();
            const auto& slot = this->mSlots[c];
            if (!slot.mShown) continue;
            const auto farEdge = slot.mRaw.mOrigin + slot.mRaw.mSize;
            end = { std::max(end.x, farEdge.x), std::max(end.y, farEdge.y) };
            const auto& n = this->mTree.node(c);
            if (n.mType != ControlType::ScrollView && !slot.mStyle.mClipChildren)
                pending.insert(pending.end(), n.mChildren.rbegin(), n.mChildren.rend());
        }
        auto span = layoutSize(
            end - glm::vec2{ std::min(bounds.mOrigin.x, viewport.mOrigin.x), std::min(bounds.mOrigin.y, viewport.mOrigin.y) }
        );
        owner.mResult.mScrollExtent = layoutSize(span - viewport.mSize);
        const auto limit = owner.mResult.mScrollExtent;
        owner.mResult.mScrollOffset = { std::min(limit.x, owner.mScrollRequest.x), std::min(limit.y, owner.mScrollRequest.y) };
        auto role = [&](ControlIndex c, glm::vec2 shift, ControlIndex source, bool portClip) {
            auto& target = this->mSlots[c];
            target.mRoleOwner = owner.mLifetime;
            if (target.mShift == shift && target.mClipSource == source && target.mPortClip == portClip) return;
            target.mShift = shift;
            target.mClipSource = source;
            target.mPortClip = portClip;
            for (auto p = c; p != id && this->mTree.alive(p); p = this->mTree.node(p).mParent)
                this->mSlots[p].mPending = true;
        };
        std::vector<ControlIndex> targets;
        if (content != NoControl)
            targets.push_back(content);
        else
            targets = this->mTree.node(port).mChildren;
        if (port != id && port != content) targets.push_back(port);
        if (targets != owner.mScrollTargets) {
            for (auto old : owner.mScrollTargets)
                if (this->mTree.alive(old) && this->mSlots[old].mRoleOwner == owner.mLifetime) role(old, {}, NoControl, false);
            owner.mScrollTargets = targets;
        }
        for (auto target : targets) {
            const bool isPort = target == port;
            if (isPort && target != content)
                role(target, {}, NoControl, true);
            else
                role(target, -owner.mResult.mScrollOffset, port, isPort);
        }
        owner.mOldPort = port;
    }
    void LayoutEngine::project(ControlIndex id, glm::vec2 shift, UiRect clip, bool shown, bool allowClip) {
        auto& slot = this->mSlots[id];
        const auto& st = slot.mStyle;
        allowClip = st.mAllowClip.value_or(allowClip);
        if (slot.mClipSource != NoControl) {
            const auto& port = this->mSlots[slot.mClipSource].mRaw;
            clip = intersectLayout(clip, { port.mOrigin + shift, port.mSize });
        }
        shift = layoutPoint(shift + slot.mShift);
        shown = shown && slot.mShown;
        const auto parentClip = allowClip ? clip : this->mFrame;
        if (slot.mLocalClip)
            clip = intersectLayout(
                clip, { layoutPoint(slot.mRaw.mOrigin + shift) + slot.mLocalClip->mOrigin, slot.mLocalClip->mSize }
            );
        UiRect rect{ layoutPoint(slot.mRaw.mOrigin + shift), slot.mRaw.mSize };
        if (st.mClipChildren || slot.mOldPort == id || slot.mPortClip) {
            auto inset = this->evaluate(st.mClipOffset, id, rect.mSize, rect.mSize, rect.mSize);
            clip = intersectLayout(clip, { rect.mOrigin + inset, layoutSize(rect.mSize - inset * 2.f) });
        }
        if (slot.mProjected && !slot.mPending && slot.mInputShift == shift && sameRect(slot.mInputClip, clip)
            && slot.mInputShown == shown && slot.mClipped == allowClip && sameRect(parentClip, slot.mResult.mParentClip))
            return;
        if (!this->consume()) return;
        slot.mClipped = allowClip;
        const auto drawClip = allowClip ? clip : this->mFrame;
        if (!slot.mProjected || !sameRect(rect, slot.mResult.mRect) || !sameRect(drawClip, slot.mResult.mClip)
            || !sameRect(parentClip, slot.mResult.mParentClip) || slot.mResult.mVisible != shown)
            this->mTree.node(id).mDrawDirty = true;
        slot.mResult.mRect = rect;
        slot.mResult.mClip = drawClip;
        slot.mResult.mParentClip = parentClip;
        slot.mResult.mVisible = shown;
        slot.mProjected = true;
        slot.mPending = false;
        slot.mInputShift = shift;
        slot.mInputShown = shown;
        slot.mInputClip = clip;
        for (auto child : this->mTree.node(id).mChildren)
            this->project(child, shift, clip, shown, allowClip);
    }
} // namespace perlin::ui::engine::json
