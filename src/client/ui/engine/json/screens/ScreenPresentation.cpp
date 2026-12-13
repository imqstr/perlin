#include "client/ui/engine/json/screens/ScreenPresentation.hpp"
#include "client/ui/engine/draw/BatchVisibility.hpp"
#include "client/ui/engine/json/controls/EditProjection.hpp"
#include "client/ui/engine/json/custom/HudRenderers.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    ScreenPresentation::ScreenPresentation(
        ControlTree& tree, LayoutEngine& layout, UiServices& services, CustomRendererRegistry& registry,
        UiBehaviourSwitches switches
    )
        : mTree{ tree }, mLayout{ layout }, mServices{ services }, mRegistry{ registry }, mSwitches{ switches } {
    }
    void ScreenPresentation::prepare(const ScreenInfo& screen, const UiFrameInputs& frame, bool drawn) {
        this->mHasPresentationControls = false;
        this->mFrameChanged = this->mExtent != frame.mExtent || this->mGuiScale != frame.mGuiScale;
        this->mExtent = frame.mExtent;
        this->mGuiScale = frame.mGuiScale;
        this->mSlots.resize(this->mTree.capacity());
        for (ControlIndex id{}; id < this->mSlots.size(); ++id)
            if (!this->mTree.alive(id) || this->mSlots[id].mIdentity != this->mTree.node(id).mIdentity) this->mSlots[id] = {};
        if (!this->mTree.alive(this->mTree.root())) return;
        struct Visit {
            ControlIndex mId{};
            float mAlpha{ 1.f };
            bool mShown{ true };
        };
        std::vector<Visit> todo{ { this->mTree.root() } };
        auto settings = frame.mHud ? frame.mHud->mUi.get() : nullptr;
        while (!todo.empty()) {
            auto visit = todo.back();
            todo.pop_back();
            auto id = visit.mId;
            auto& n = this->mTree.node(id);
            auto& slot = this->mSlots[id];
            slot.mIdentity = n.mIdentity;
            float alpha = 1.f;
            std::optional<HudControlRole> role;
            if (settings) {
                if (auto a = settings->mControlAlpha.find(n.mName);
                    a != settings->mControlAlpha.end() && std::isfinite(a->second))
                    alpha = std::clamp(a->second, 0.f, 1.f);
                if (auto r = settings->mControlRoles.find(n.mName); r != settings->mControlRoles.end()) role = r->second;
            }
            if (role != slot.mRole) {
                slot.mRole = role;
                slot.mCancelled = false;
                slot.mImage.reset();
                slot.mImageRect.reset();
                slot.mSource.reset();
                n.mDrawDirty = true;
            }
            if (alpha != slot.mAlpha) {
                slot.mAlpha = alpha;
                n.mDrawDirty = true;
            }
            const float inherited = static_cast<float>(n.mAlpha) * alpha * visit.mAlpha;
            slot.mEffective = std::isfinite(inherited) ? std::clamp(inherited, 0.f, 1.f) : 0.f;
            slot.mShown = visit.mShown && n.mVisible && n.mEnabled;
            const bool label = n.mType == ControlType::Label || n.mType == ControlType::LabelCycler;
            this->mHasPresentationControls |= label || role.has_value() || n.mType == ControlType::Custom;
            if (label) this->labels(id, screen, frame, drawn && slot.mShown);
            if (!n.mChildren.empty()) {
                const float child = draw::controlFlag(n, "propagate_alpha") ? inherited : visit.mAlpha;
                for (auto it = n.mChildren.rbegin(); it != n.mChildren.rend(); ++it)
                    todo.push_back({ *it, child, slot.mShown });
            }
        }
    }
    void ScreenPresentation::labels(ControlIndex id, const ScreenInfo& screen, const UiFrameInputs& frame, bool drawn) {
        auto& slot = this->mSlots[id];
        auto& n = this->mTree.node(id);
        if (!drawn) return;
        auto value = this->mTree.property(id, "text");
        std::string source = value.string() ? *value.string() : std::string{};
        auto& events = this->mServices.mEvents;
        bool coordinates = slot.mRole == HudControlRole::Coordinates && frame.mHud && frame.mHud->mUi;
        if (coordinates) {
            bool show = true;
            if (events.wants(UiEventKind::DisplayCoordinates)) events.displayCoordinates(show);
            auto pos = frame.mHud->mUi->mCoordinates;
            if (show && events.wants(UiEventKind::Coordinates)) events.coordinates(pos);
            source = show ? std::to_string(pos.x) + ", " + std::to_string(pos.y) + ", " + std::to_string(pos.z) : std::string{};
        }
        bool rewrite = events.wants(UiEventKind::RewriteText);
        slot.mLabelChanged =
            this->mFrameChanged || n.mLayoutDirty || !slot.mSource || *slot.mSource != source || slot.mRewriting != rewrite;
        if (!slot.mLabelChanged) return;
        this->rewrite(id, screen, std::move(source), rewrite);
    }
    void ScreenPresentation::rewrite(ControlIndex id, const ScreenInfo& screen, std::string source, bool enabled) {
        auto& slot = this->mSlots[id];
        slot.mSource = source;
        slot.mRewriting = enabled;
        if (enabled) this->mServices.mEvents.rewriteText(screen, this->mTree.node(id).mName, source);
        if (enabled || slot.mRole == HudControlRole::Coordinates)
            slot.mDisplay = std::move(source);
        else
            slot.mDisplay.reset();
        this->mLayout.setDisplayText(id, slot.mDisplay);
    }
    void ScreenPresentation::relayout(const ScreenInfo& screen, const UiFrameInputs& frame) {
        bool measureAgain{};
        for (ControlIndex id{}; id < this->mSlots.size(); ++id) {
            auto& slot = this->mSlots[id];
            if (!slot.mSource || !slot.mShown) continue;
            const auto box = this->mLayout.result(id);
            if (!box) continue;
            if (!slot.mLabelChanged && slot.mRewriting && slot.mMeasuredRect && !sameRect(*slot.mMeasuredRect, box->mRect)) {
                this->rewrite(id, screen, *slot.mSource, true);
                slot.mLabelChanged = true;
                measureAgain |= this->mTree.node(id).mLayoutDirty;
            }
            slot.mMeasuredRect = box->mRect;
        }
        if (measureAgain) {
            this->mLayout.layout(frame);
            for (ControlIndex id{}; id < this->mSlots.size(); ++id)
                if (this->mSlots[id].mMeasuredRect)
                    if (const auto box = this->mLayout.result(id)) this->mSlots[id].mMeasuredRect = box->mRect;
        }
    }
    void ScreenPresentation::controls(const ScreenInfo& screen, const UiFrameInputs& frame, draw::GeometryContext* transient) {
        if (!transient || !this->mHasPresentationControls || !this->mTree.alive(this->mTree.root())) return;
        struct Visit {
            ControlIndex mId;
            ControlIndex mPlaceholder;
        };
        std::vector<Visit> pending{
            { this->mTree.root(), NoControl }
        };
        while (!pending.empty()) {
            auto [id, placeholder] = pending.back();
            pending.pop_back();
            auto& n = this->mTree.node(id);
            auto box = this->mLayout.result(id);
            if (id == placeholder || !draw::batchSubtree(n, box)) continue;
            if (n.mType == ControlType::EditBox) {
                auto display = n.mBag.find("#edit_display_text");
                if (display != n.mBag.end() && display->second.string() && !display->second.string()->empty()) {
                    auto children = editChildren(this->mTree, id);
                    if (children.mPlaceholder != children.mText) placeholder = children.mPlaceholder;
                }
            }
            for (auto it = n.mChildren.rbegin(); it != n.mChildren.rend(); ++it)
                pending.push_back({ *it, placeholder });
            if (!draw::batchEntry(*box)) continue;
            auto& slot = this->mSlots[id];
            if (n.mType == ControlType::Label || n.mType == ControlType::LabelCycler) {
                bool wants = this->mServices.mEvents.wants(UiEventKind::TextPlacement);
                if (wants
                    && (slot.mLabelChanged || !slot.mOriginalPlacement || !sameRect(*slot.mOriginalPlacement, box->mRect))) {
                    slot.mOriginalPlacement = box->mRect;
                    auto placed = box->mRect;
                    this->mServices.mEvents.textPlacement(screen, n.mName, placed);
                    slot.mPlacement = placed;
                    n.mDrawDirty = true;
                } else if (!wants && slot.mPlacement) {
                    slot.mPlacement.reset();
                    slot.mOriginalPlacement.reset();
                    n.mDrawDirty = true;
                }
                slot.mLabelChanged = false;
            }
            if (n.mType == ControlType::Custom) {
                auto renderer = this->mTree.property(id, "renderer");
                auto name = renderer.string() ? *renderer.string() : std::string{};
                if (slot.mRenderer != name) {
                    slot.mRenderer = name;
                    slot.mCustom = this->mRegistry.create(name);
                    slot.mCancelled = false;
                }
            }
            if (slot.mRole && slot.mRole != HudControlRole::Coordinates
                && !(slot.mCustom && nativeHudEvent(slot.mRenderer, *slot.mRole)))
                this->event(id, frame, *transient, box->mRect);
            if (slot.mCustom) {
                auto bag = this->mTree.scalarBag(id);
                for (const auto& [key, v] : n.mProperties)
                    if (auto s = v.scalar()) bag.mValues.try_emplace(perlin::ui::engine::fnv1a32Hash(key), *s);
                slot.mCustom->update(
                    frame.mDeltaSeconds,
                    { frame, bag, &this->mTree, id, transient, box->mRect, box->mClip, slot.mEffective, &this->mScreenEvents }
                );
                n.mDrawDirty = true;
            }
        }
    }
    std::vector<std::uint32_t> ScreenPresentation::takeEvents() {
        std::vector<std::uint32_t> events;
        events.swap(this->mScreenEvents);
        return events;
    }
    void ScreenPresentation::event(ControlIndex id, const UiFrameInputs& frame, draw::GeometryContext& draw, const UiRect& rect) {
        auto& slot = this->mSlots[id];
        auto& events = this->mServices.mEvents;
        bool cancel = false;
        std::optional<UiTextureHandle> image;
        std::optional<UiRect> imageRect;
        switch (*slot.mRole) {
        case HudControlRole::HotbarSelection:
            if (events.wants(UiEventKind::HotbarSelected)) {
                auto path = this->mTree.property(id, "texture");
                if (path.string()) {
                    auto info = this->mServices.mAssets.texture(*path.string());
                    if (info.mStatus == UiAssetStatus::Ready) {
                        auto dst = rect;
                        auto handle = info.mHandle;
                        events.hotbarSelected(draw, handle, dst, cancel);
                        image = handle;
                        imageRect = dst;
                    }
                }
            }
            break;
        case HudControlRole::Crosshair:
            if (events.wants(UiEventKind::Crosshair)) events.crosshair(draw, rect, cancel);
            break;
        case HudControlRole::HoverBox:
            if (events.wants(UiEventKind::HoverBox)) {
                auto v = this->mTree.property(id, "text");
                events.hoverBox(draw, rect, v.string() ? std::string_view{ *v.string() } : std::string_view{}, cancel);
            }
            break;
        case HudControlRole::MobEffects:
            if (events.wants(UiEventKind::MobEffects)) events.mobEffects(draw, rect, frame.mHud->mEffects, cancel);
            break;
        case HudControlRole::FlyingItems:
            if (events.wants(UiEventKind::FlyingItems)) events.flyingItems(draw, frame.mHud->mUi->mFlyingItems, cancel);
            break;
        case HudControlRole::Coordinates:
            break;
        }
        if (slot.mCancelled != cancel || image != slot.mImage || bool(imageRect) != bool(slot.mImageRect)
            || (imageRect && slot.mImageRect && !sameRect(*imageRect, *slot.mImageRect)))
            this->mTree.node(id).mDrawDirty = true;
        slot.mCancelled = cancel;
        slot.mImage = image;
        slot.mImageRect = imageRect;
    }
    float ScreenPresentation::alpha(ControlIndex id) const {
        return this->mSlots[id].mAlpha;
    }
    std::optional<std::string_view> ScreenPresentation::label(ControlIndex id) const {
        return this->mSlots[id].mDisplay;
    }
    UiRect ScreenPresentation::placement(ControlIndex id, const UiRect& original) const {
        return this->mSlots[id].mPlacement.value_or(original);
    }
    bool ScreenPresentation::image(ControlIndex id, UiTextureInfo& info, UiRect& rect) const {
        const auto& slot = this->mSlots[id];
        if (slot.mImage) info.mHandle = *slot.mImage;
        if (slot.mImageRect) rect = *slot.mImageRect;
        return !slot.mCancelled;
    }
    void ScreenPresentation::custom(ControlIndex id, draw::GeometryContext& draw, const UiRect& rect) {
        auto& slot = this->mSlots[id];
        if (slot.mCustom && !slot.mCancelled) slot.mCustom->draw(draw, rect);
    }
    void ScreenPresentation::finish(const ScreenInfo& screen, draw::GeometryContext& transient) {
        auto& events = this->mServices.mEvents;
        if (events.wants(UiEventKind::ControlTree)) {
            std::vector<ControlInfo> controls;
            for (ControlIndex i{}; i < this->mSlots.size(); ++i)
                if (this->mTree.alive(i)) {
                    if (auto b = this->mLayout.result(i))
                        controls.push_back({ this->mTree.node(i).mName, b->mRect, this->mSlots[i].mEffective });
                }
            events.controlTree(screen, ControlTreeView{ controls }, transient);
        }
        if (events.wants(UiEventKind::ScreenDrawn)) events.screenDrawn(screen, transient);
    }
} // namespace perlin::ui::engine::json
