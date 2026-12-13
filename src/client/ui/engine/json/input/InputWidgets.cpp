#include "client/ui/engine/json/input/InputWidgets.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/anim/AnimationSystem.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/input/ButtonMappings.hpp"
#include "client/ui/engine/json/input/InputHistory.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/vec2.hpp>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    namespace {
        using Id = ControlIndex;
        bool widget(ControlType type) {
            switch (type) {
            case ControlType::Button:
            case ControlType::Toggle:
            case ControlType::Dropdown:
            case ControlType::Slider:
            case ControlType::ScrollView:
            case ControlType::SelectionWheel:
            case ControlType::TooltipTrigger:
                return true;
            default:
                return false;
            }
        }
        std::string str(const ControlTree& t, Id id, std::string_view key) {
            const auto v = t.property(id, key);
            return v.string() ? *v.string() : std::string{};
        }
        double number(const UiValue* v, double fallback) {
            if (auto i = std::get_if<std::int64_t>(v)) return static_cast<double>(*i);
            if (auto d = std::get_if<double>(v); d && std::isfinite(*d)) return *d;
            return fallback;
        }
        double num(const ControlTree& t, Id id, std::string_view key, double fallback) {
            return number(t.property(id, key).scalar(), fallback);
        }
        bool flag(const ControlTree& t, Id id, std::string_view key, bool fallback = false) {
            auto v = t.property(id, key);
            auto b = std::get_if<bool>(v.scalar());
            return b ? *b : fallback;
        }
        bool active(const ControlTree& t, Id id) {
            if (!t.alive(id)) return false;
            while (t.alive(id)) {
                const auto& n = t.node(id);
                if (!n.mEnabled || !n.mVisible) return false;
                id = n.mParent;
            }
            return true;
        }
        bool same(const ControlTree& t, Id id, std::uint64_t identity) {
            return t.alive(id) && t.node(id).mIdentity == identity;
        }
        Id ancestor(const ControlTree& t, Id id, ControlType type) {
            while (t.alive(id)) {
                if (t.node(id).mType == type) return id;
                id = t.node(id).mParent;
            }
            return NoControl;
        }
        Id named(const ControlTree& t, Id root, std::string_view name) {
            if (!t.alive(root) || name.empty()) return NoControl;
            if (name.starts_with("/")) name.remove_prefix(1);
            if (auto slash = name.find('/'); slash != name.npos) {
                auto first = named(t, root, name.substr(0, slash));
                return named(t, first, name.substr(slash + 1));
            }
            std::vector<Id> pending(t.node(root).mChildren.rbegin(), t.node(root).mChildren.rend());
            while (!pending.empty()) {
                auto id = pending.back();
                pending.pop_back();
                const auto& n = t.node(id);
                if (n.mName == name) return id;
                pending.insert(pending.end(), n.mChildren.rbegin(), n.mChildren.rend());
            }
            return NoControl;
        }
        Id role(const ControlTree& t, Id owner, std::string_view key) {
            return named(t, owner, str(t, owner, key));
        }
        bool inRole(const ControlTree& t, Id hit, Id owner, std::string_view key) {
            const auto part = role(t, owner, key);
            if (part == NoControl) return false;
            while (t.alive(hit) && hit != owner) {
                if (hit == part) return true;
                hit = t.node(hit).mParent;
            }
            return false;
        }
        bool scrollPart(const ControlTree& t, Id hit, Id owner) {
            return inRole(t, hit, owner, "scrollbar_box") || inRole(t, hit, owner, "scrollbar_track")
                   || inRole(t, hit, owner, "scrollbar_track_button") || inRole(t, hit, owner, "scrollbar_touch_button");
        }
        Id targetWidget(const ControlTree& t, Id hit) {
            Id nearest = NoControl;
            for (auto id = hit; t.alive(id); id = t.node(id).mParent) {
                auto type = t.node(id).mType;
                if (type == ControlType::ScrollView && scrollPart(t, hit, id)) return id;
                if (type == ControlType::Slider
                    && (inRole(t, hit, id, "slider_box_control") || inRole(t, hit, id, "slider_track_button")
                        || inRole(t, hit, id, "slider_small_decrease_button")
                        || inRole(t, hit, id, "slider_small_increase_button")))
                    return id;
                if (type == ControlType::SelectionWheel) return id;
                if (nearest == NoControl && widget(type)) nearest = id;
            }
            return nearest;
        }
        void moveThumb(ControlTree& t, const LayoutEngine& layout, Id thumb, Id owner, int axis, double value) {
            const auto box = layout.result(thumb), track = layout.result(owner);
            if (!box || !track) return;
            const bool vertical = axis == 1;
            auto parent = layout.result(t.node(thumb).mParent);
            if (!parent) return;
            auto from = str(t, thumb, "anchor_from");
            auto factor = .5;
            if ((vertical && from.starts_with("top")) || (!vertical && from.ends_with("left"))) factor = 0.;
            if ((vertical && from.starts_with("bottom")) || (!vertical && from.ends_with("right"))) factor = 1.;
            auto to = str(t, thumb, "anchor_to");
            double own = .5;
            if ((vertical && to.starts_with("top")) || (!vertical && to.ends_with("left"))) own = 0.;
            if ((vertical && to.starts_with("bottom")) || (!vertical && to.ends_with("right"))) own = 1.;
            const double travel = std::max(0.f, track->mRect.mSize[axis] - box->mRect.mSize[axis]);
            auto offsets = t.property(thumb, "offset");
            DefValue::Array pair{ DefValue(UiValue(0.)), DefValue(UiValue(0.)) };
            if (offsets.array() && offsets.array()->size() == 2) pair = *offsets.array();
            pair[static_cast<std::size_t>(axis)] = DefValue(UiValue(
                track->mRect.mOrigin[axis] - parent->mRect.mOrigin[axis] + travel * value - parent->mRect.mSize[axis] * factor
                + box->mRect.mSize[axis] * own
            ));
            t.setProperty(thumb, "offset", DefValue(std::move(pair)));
        }
        void state(ControlTree& t, Id id, std::string_view key, UiValue value) {
            DefValue field(std::move(value));
            t.setProperty(id, key, field);
            t.setBagValue(id, "#" + std::string(key), field);
        }
        void show(ControlTree& t, Id id, bool value) {
            if (t.alive(id)) t.setProperty(id, "visible", DefValue(UiValue(value)));
        }
        void choose(
            ControlTree& t, Id owner, std::initializer_list<std::string_view> keys,
            std::initializer_list<std::string_view> preference
        ) {
            Id selected = NoControl;
            for (auto key : preference) {
                selected = role(t, owner, key);
                if (selected != NoControl) break;
            }
            for (auto key : keys) {
                auto child = role(t, owner, key);
                show(t, child, child == selected);
            }
        }
        bool checked(const ControlTree& t, Id id) {
            return flag(t, id, "toggle_state", flag(t, id, "toggle_default_state"));
        }
        std::int64_t contact(const ScreenEventData& e) {
            auto it = e.mBag.mValues.find(fnv1a32Hash("#touch_id"));
            if (it == e.mBag.mValues.end()) return 0;
            auto v = std::get_if<std::int64_t>(&it->second);
            return v ? *v : 0;
        }
        int direction(const ScreenEventData& e) {
            auto name = std::get_if<std::string>(&e.mValue);
            if (!name) return 0;
            if (*name == "left" || *name == "up") return -1;
            if (*name == "right" || *name == "down") return 1;
            return 0;
        }
        ViewRequestBits send(
            const ControlTree& t, Id id, IScreenLogic& logic, ScreenEventData base, ScreenEventKind kind, std::string name,
            UiValue value
        ) {
            if (!t.alive(id) || !logic.alive()) return 0;
            base.mKind = kind;
            base.mId = fnv1a32Hash(name.empty() ? std::string_view(t.node(id).mName) : std::string_view(name));
            base.mValue = std::move(value);
            auto bag = inputBag(t, id);
            for (const auto& v : base.mBag.mValues)
                bag.mValues.try_emplace(v.first, v.second);
            bag.mValues[fnv1a32Hash("#control_name")] = t.node(id).mName;
            base.mBag = std::move(bag);
            return logic.sendEvent(base);
        }
        bool stopped(ViewRequestBits bits) {
            return (bits & (ViewRequest::ConsumeDispatch | ViewRequest::ConsumeQueue)) != 0;
        }
        int partStep(const ControlTree& t, Id owner, Id hit, const ScreenEventData& base) {
            for (const auto& [key, step] : {
                     std::pair{ "slider_small_increase_button", 1  },
                     std::pair{ "slider_small_decrease_button", -1 }
            }) {
                auto name = str(t, owner, key);
                if (!name.empty() && (fnv1a32Hash(name) == base.mFromButtonId || inRole(t, hit, owner, key))) return step;
            }
            return 0;
        }
    } // namespace
    InputWidgets::InputWidgets(UiBehaviourSwitches switches) : mSwitches{ switches } {
    }
    void InputWidgets::sync(ControlTree& t) {
        if (this->mTree == &t && this->mGeneration == t.generation()) return;
        if (this->mTree != &t) {
            this->mStates.clear();
            this->mCapture = {};
            this->mHover = {};
            this->mTooltip = {};
            this->mLockedHover = {};
        }
        if (!same(t, this->mTooltip.mId, this->mTooltip.mIdentity)) this->mTooltip = {};
        if (!same(t, this->mHover.mId, this->mHover.mIdentity)) this->mHover = {};
        this->mTree = &t;
        this->mGeneration = t.generation();
        this->mStates.resize(t.capacity());
        this->mWidgets.clear();
        this->mRadios.clear();
        if (!t.alive(t.root())) return;
        std::vector<Id> todo{ t.root() };
        while (!todo.empty()) {
            auto id = todo.back();
            todo.pop_back();
            const auto& n = t.node(id);
            todo.insert(todo.end(), n.mChildren.rbegin(), n.mChildren.rend());
            if (!widget(n.mType)) continue;
            this->mWidgets.push_back(id);
            auto& slot = this->mStates[id];
            if (slot.mIdentity != n.mIdentity) {
                slot = {};
                slot.mIdentity = n.mIdentity;
            }
            if (n.mType == ControlType::Toggle || n.mType == ControlType::Dropdown) {
                if (t.property(id, "toggle_state").isNull()) state(t, id, "toggle_state", checked(t, id));
                auto group = str(t, id, "toggle_name");
                if (flag(t, id, "radio_toggle_group") && !group.empty()) this->mRadios[group].push_back(id);
            } else if (n.mType == ControlType::Slider && t.property(id, "slider_value").isNull())
                state(t, id, "slider_value", 0.);
        }
        for (const auto& entry : this->mRadios) {
            const auto& members = entry.second;
            Id selected = NoControl;
            double forced = -1, initial = -1;
            for (auto id : members) {
                if (forced < 0) forced = num(t, id, "toggle_group_forced_index", -1);
                if (initial < 0) initial = num(t, id, "toggle_group_default_selected", -1);
                if (selected == NoControl && checked(t, id)) selected = id;
            }
            if (forced >= 0 && forced < static_cast<double>(members.size()))
                selected = members[static_cast<std::size_t>(forced)];
            else if (selected == NoControl && initial >= 0 && initial < static_cast<double>(members.size()))
                selected = members[static_cast<std::size_t>(initial)];
            if (selected != NoControl)
                for (auto id : members)
                    state(t, id, "toggle_state", id == selected);
        }
        for (auto id : this->mWidgets)
            this->paint(t, id, true);
    }
    void InputWidgets::paint(ControlTree& t, Id id, bool force) {
        auto& slot = this->mStates[id];
        const auto& n = t.node(id);
        const auto field = n.mBag.find("#focused");
        const auto* focused = field == n.mBag.end() ? nullptr : std::get_if<bool>(field->second.scalar());
        const bool enabled = active(t, id);
        const bool hovered = enabled ? ((focused && *focused) || (this->mHover.mId == id && same(t, id, this->mHover.mIdentity)))
                                     : (this->mLockedHover.mId == id && same(t, id, this->mLockedHover.mIdentity));
        const bool pressed =
            this->mCapture.mOwner.mId == id && same(t, id, this->mCapture.mOwner.mIdentity) && !this->mCapture.mScrollDrag;
        const bool on = checked(t, id);
        const auto signature = (hovered ? 1 : 0) | (pressed ? 2 : 0) | (enabled ? 4 : 0) | (on ? 8 : 0);
        if (!force && slot.mVisual == signature) return;
        slot.mVisual = signature;
        if (n.mType == ControlType::Button) {
            const auto key = !enabled  ? "locked_control"
                             : pressed ? "pressed_control"
                             : hovered ? "hover_control"
                                       : "default_control";
            choose(
                t, id, { "default_control", "hover_control", "pressed_control", "locked_control" }, { key, "default_control" }
            );
        } else if (n.mType == ControlType::Toggle || n.mType == ControlType::Dropdown) {
            auto prefix = on ? std::string("checked") : std::string("unchecked");
            auto normal = prefix + "_control", hover = prefix + "_hover_control", locked = prefix + "_locked_control",
                 lockedHover = prefix + "_locked_hover_control";
            auto showKey = enabled ? (hovered ? hover : normal) : (hovered ? lockedHover : locked);
            choose(
                t,
                id,
                { "checked_control",
                  "unchecked_control",
                  "checked_hover_control",
                  "unchecked_hover_control",
                  "checked_locked_control",
                  "unchecked_locked_control",
                  "checked_locked_hover_control",
                  "unchecked_locked_hover_control" },
                { showKey, enabled ? normal : locked, normal }
            );
            if (n.mType == ControlType::Dropdown) {
                auto content = role(t, id, "dropdown_content_control");
                if (content == NoControl && this->mSwitches.mDropdownSiblingContent && t.alive(n.mParent)) {
                    const auto name = str(t, id, "dropdown_content_control");
                    if (!name.empty())
                        for (auto sibling : t.node(n.mParent).mChildren)
                            if (sibling != id && t.node(sibling).mName == name) {
                                content = sibling;
                                break;
                            }
                }
                show(t, content, on);
            }
        } else if (n.mType == ControlType::Slider) {
            choose(
                t,
                id,
                { "background_control", "background_hover_control" },
                { hovered ? "background_hover_control" : "background_control", "background_control" }
            );
            choose(
                t,
                id,
                { "progress_control", "progress_hover_control" },
                { hovered ? "progress_hover_control" : "progress_control", "progress_control" }
            );
        } else if (n.mType == ControlType::TooltipTrigger && this->mTooltip.mId != id) {
            show(t, role(t, id, "tooltip_top_content_control"), false);
            show(t, role(t, id, "tooltip_bottom_content_control"), false);
        }
    }
    void InputWidgets::setHover(ControlTree& t, Id id) {
        const auto prior = this->mHover;
        this->mHover = t.alive(id) ? Ref{ id, t.node(id).mIdentity } : Ref{};
        if (same(t, prior.mId, prior.mIdentity)) this->paint(t, prior.mId);
        if (t.alive(id)) this->paint(t, id);
    }
    void InputWidgets::setTooltip(ControlTree& t, LayoutEngine& layout, Id id) {
        auto apply = [&](Id host, bool opened) {
            auto areaName = str(t, host, "tooltip_area");
            auto area = named(t, t.root(), areaName);
            if (area == NoControl) area = host;
            auto part = [&](std::string_view key) {
                auto local = role(t, host, key);
                return local != NoControl ? local : named(t, area, str(t, host, key));
            };
            auto top = part("tooltip_top_content_control"), bottom = part("tooltip_bottom_content_control");
            auto r = layout.result(host), a = layout.result(area);
            bool above = r && a && r->mRect.mOrigin.y + r->mRect.mSize.y * .5f >= a->mRect.mOrigin.y + a->mRect.mSize.y * .5f;
            if (top == NoControl) above = false;
            if (bottom == NoControl) above = true;
            show(t, top, opened && above);
            show(t, bottom, opened && !above);
            state(t, host, "tooltip_visible", opened);
        };
        if (this->mTooltip.mId == id && same(t, id, this->mTooltip.mIdentity)) return;
        if (same(t, this->mTooltip.mId, this->mTooltip.mIdentity)) apply(this->mTooltip.mId, false);
        this->mTooltip = {};
        if (active(t, id)) {
            this->mTooltip = { id, t.node(id).mIdentity };
            apply(id, true);
        }
    }

    glm::vec2 InputWidgets::offset(const ControlTree& t, const LayoutEngine& layout, Id id) {
        const auto* r = layout.result(id);
        if (!t.alive(id) || !r) return {};
        auto& s = this->mStates[id];
        if (!s.mHasScroll || s.mScrollObserved != r->mScrollOffset) {
            s.mScrollRequest = r->mScrollOffset;
            s.mScrollObserved = r->mScrollOffset;
            s.mHasScroll = true;
        }
        return glm::clamp(s.mScrollRequest, glm::vec2{}, r->mScrollExtent);
    }
    void InputWidgets::scroll(ControlTree& t, LayoutEngine& layout, Id id, glm::vec2 point) {
        auto r = layout.result(id);
        if (!r || !std::isfinite(point.x) || !std::isfinite(point.y)) return;
        auto value = glm::clamp(point, glm::vec2{}, r->mScrollExtent);
        auto& slot = this->mStates[id];
        slot.mHasScroll = true;
        slot.mScrollRequest = value;
        slot.mScrollObserved = r->mScrollOffset;
        layout.setScrollOffset(id, value);
        const int axis = r->mScrollExtent.y > 0 ? 1 : 0;
        auto track = role(t, id, "scrollbar_track");
        moveThumb(
            t,
            layout,
            role(t, id, "scrollbar_box"),
            track == NoControl ? id : track,
            axis,
            r->mScrollExtent[axis] > 0 ? value[axis] / r->mScrollExtent[axis] : 0
        );

        t.setBagValue(id, "#scroll_offset", DefValue(UiValue(static_cast<double>(value[axis]))));
    }
    bool InputWidgets::toggle(ControlTree& t, Id id, int dir, Id& selected) {
        selected = id;
        auto name = str(t, id, "toggle_name");
        if (flag(t, id, "radio_toggle_group") && !name.empty()) {
            auto it = this->mRadios.find(name);
            if (it == this->mRadios.end()) return false;
            const auto& items = it->second;
            for (auto member : items) {
                auto forced = num(t, member, "toggle_group_forced_index", -1);
                if (forced >= 0 && forced < static_cast<double>(items.size()) && items[static_cast<std::size_t>(forced)] != id)
                    return false;
                if (forced >= 0 && dir) return false;
            }
            if (dir) {
                if (!flag(t, id, "enable_directional_toggling")) return false;
                auto found = std::ranges::find(items, id);
                if (found == items.end()) return false;
                auto cursor = static_cast<std::ptrdiff_t>(found - items.begin()),
                     count = static_cast<std::ptrdiff_t>(items.size());
                for (std::ptrdiff_t steps{}; steps < count; ++steps) {
                    cursor += dir;
                    if (cursor < 0 || cursor >= count) {
                        if (!this->mSwitches.mWidgetRadioWraps) return false;
                        cursor = (cursor + count) % count;
                    }
                    if (active(t, items[static_cast<std::size_t>(cursor)])) {
                        selected = items[static_cast<std::size_t>(cursor)];
                        break;
                    }
                }
            }
            if (checked(t, selected)) return false;
            for (auto member : items) {
                state(t, member, "toggle_state", member == selected);
                this->paint(t, member);
            }
            return true;
        }
        if (dir && !flag(t, id, "enable_directional_toggling")) return false;
        state(t, id, "toggle_state", !checked(t, id));
        this->paint(t, id);
        return true;
    }
    namespace {
        bool verticalSlider(const ControlTree& t, Id id) {
            return str(t, id, "slider_direction") == "vertical";
        }
        void sliderParts(ControlTree& t, LayoutEngine& layout, Id id, double value, bool growsUp) {
            for (auto key : { "progress_control", "progress_hover_control" }) {
                auto part = role(t, id, key);
                if (t.alive(part)) t.setProperty(part, "clip_ratio", DefValue(UiValue(1. - value)));
            }
            auto thumb = role(t, id, "slider_box_control");
            auto box = layout.result(thumb), track = layout.result(id);
            if (!box || !track || thumb == NoControl) return;
            const bool vertical = verticalSlider(t, id);
            int axis = vertical ? 1 : 0;
            if (flag(t, id, "slider_inverted") != (vertical && growsUp)) value = 1. - value;
            moveThumb(t, layout, thumb, id, axis, value);
        }
    } // namespace
    ViewRequestBits InputWidgets::slider(
        ControlTree& t, LayoutEngine& layout, Id id, ScreenEventData base, int relative, bool finish, IScreenLogic& logic
    ) {
        const auto identity = t.node(id).mIdentity;
        auto old = std::clamp(num(t, id, "slider_value", 0), 0., 1.), value = old;
        auto count = std::clamp(std::trunc(num(t, id, "slider_steps", 0)), 0., 65536.);
        auto intervals = count > 0 ? (this->mSwitches.mWidgetSliderStepsAreIntervals ? count : std::max(1., count - 1.)) : 0.;
        const bool vertical = verticalSlider(t, id), inverted = flag(t, id, "slider_inverted");
        if (relative) {
            double step = intervals ? 1. / intervals : std::clamp(num(t, id, "slider_speed", .05), 0., 1.);
            value += relative * step;
        } else if (!finish && (base.mInputMode == InputMode::Mouse || base.mInputMode == InputMode::Touch)) {
            auto track = layout.result(id);
            if (!track) return 0;
            int axis = vertical ? 1 : 0;
            auto extent = track->mRect.mSize[axis];
            if (!(extent > 0)) return 0;
            value = (base.mCursor[axis] - track->mRect.mOrigin[axis]) / extent;
            if (inverted != (vertical && this->mSwitches.mWidgetSliderVerticalGrowsUp)) value = 1. - value;
        }
        value = std::clamp(value, 0., 1.);
        if (intervals) value = std::round(value * intervals) / intervals;
        auto key = str(t, id, "slider_name");
        ViewRequestBits bits{};
        if (old != value) {
            state(t, id, "slider_value", value);
            sliderParts(t, layout, id, value, this->mSwitches.mWidgetSliderVerticalGrowsUp);
            bits = send(t, id, logic, base, ScreenEventKind::SliderChanged, key, value);
        }
        if (!stopped(bits) && same(t, id, identity))
            bits |= send(
                t, id, logic, base, finish ? ScreenEventKind::SliderFinished : ScreenEventKind::SliderNotFinished, key, value
            );
        return bits;
    }
    ViewRequestBits InputWidgets::wheel(
        ControlTree& t, LayoutEngine& layout, Id id, ScreenEventData base, int dir, WidgetAction action, IScreenLogic& logic
    ) {
        const bool commit = action == WidgetAction::Release;
        const bool analog =
            base.mInputMode == InputMode::Gamepad && (action == WidgetAction::Hover || action == WidgetAction::Drag);
        const auto count = static_cast<int>(std::clamp(std::trunc(num(t, id, "slice_count", 1)), 0., 1024.));
        if (count == 0) return 0;
        const auto old = static_cast<int>(
            std::clamp(num(t, id, "selected_slice", num(t, id, "initial_button_slice", -1)), -1., static_cast<double>(count - 1))
        );
        int selected = old;
        if (dir)
            selected = old < 0 ? (dir > 0 ? 0 : count - 1) : (old + dir + count) % count;
        else if (analog || base.mInputMode == InputMode::Mouse || base.mInputMode == InputMode::Touch) {
            auto r = layout.result(id);
            if (!r || r->mRect.mSize.x <= 0 || r->mRect.mSize.y <= 0) return 0;
            const auto relative = (base.mCursor - r->mRect.mOrigin) / r->mRect.mSize * 2.f - glm::vec2{ 1.f };
            auto radius = std::hypot(relative.x, relative.y);
            auto inner = std::max(0., num(t, id, "inner_radius", 0)), outer = std::max(0., num(t, id, "outer_radius", 1));
            if (radius < inner || radius > outer || outer <= inner || radius == 0)
                selected = -1;
            else {
                auto angle = std::atan2(static_cast<double>(relative.y), static_cast<double>(relative.x));
                constexpr auto turn = 2. * std::numbers::pi;
                if (this->mSwitches.mWidgetWheelStartsAtTop) angle += turn / 4.;
                selected = static_cast<int>(std::floor((angle / turn + 1.) * count + .5)) % count;
            }
        }
        if (old != selected) {
            state(t, id, "selected_slice", static_cast<std::int64_t>(selected));
            auto parts = t.property(id, "state_controls");
            if (parts.array()) {
                int index{};
                for (const auto& entry : *parts.array()) {
                    if (index >= count) break;
                    auto label = entry.get("control_name");
                    if (label.string()) {
                        auto child = named(t, id, *label.string());
                        if (t.alive(child)) t.setProperty(child, "selected", DefValue(UiValue(index == selected)));
                    }
                    ++index;
                }
            }
        }
        if (selected < 0 || (!commit && old == selected)) return 0;
        auto key =
            str(t,
                id,
                commit    ? "select_button_name"
                : dir < 0 ? "iterate_left_button_name"
                : dir > 0 ? "iterate_right_button_name"
                : analog  ? "analog_button_name"
                          : "hover_button_name");
        if (analog && key.empty()) key = str(t, id, "hover_button_name");
        if (key.empty() && !commit) return 0;
        return send(
            t,
            id,
            logic,
            base,
            commit ? ScreenEventKind::ButtonInteracted : ScreenEventKind::Button,
            std::move(key),
            static_cast<std::int64_t>(selected)
        );
    }
    void InputWidgets::lockedHover(ControlTree& tree, ControlIndex target) {
        this->sync(tree);
        const auto old = this->mLockedHover;
        if (old.mId == target && (target == NoControl || same(tree, target, old.mIdentity))) return;
        this->mLockedHover = tree.alive(target) ? Ref{ target, tree.node(target).mIdentity } : Ref{};
        if (same(tree, old.mId, old.mIdentity)) this->paint(tree, old.mId);
        if (tree.alive(target)) this->paint(tree, target);
    }
    void InputWidgets::cancelCapture(ControlTree& tree, LayoutEngine& layout, InputContact contact) {
        if (this->mCapture.mContact != contact || this->mCapture.mOwner.mId == NoControl) return;
        auto owner = this->mCapture.mOwner;
        this->mCapture = {};
        if (same(tree, owner.mId, owner.mIdentity)) this->paint(tree, owner.mId);
        if (!this->mSwitches.mWidgetTooltipOnHover) this->setTooltip(tree, layout, NoControl);
    }
    ViewRequestBits InputWidgets::interact(
        ControlTree& t, LayoutEngine& layout, AnimationSystem&, Id hit, WidgetAction action, ScreenEventData base, double now,
        IScreenLogic& logic, std::optional<InputContact> source
    ) {
        if (!std::isfinite(now) || !std::isfinite(base.mCursor.x) || !std::isfinite(base.mCursor.y) || !logic.alive()) return 0;
        this->sync(t);
        const auto physicalContact = source.value_or(
            InputContact{ base.mInputMode,
                          base.mInputMode == InputMode::Touch ? static_cast<std::uint32_t>(contact(base)) : base.mFromButtonId }
        );
        auto& held = this->mCapture;
        if (!same(t, held.mOwner.mId, held.mOwner.mIdentity)) held = {};
        const auto target = targetWidget(t, hit);
        auto view = ancestor(t, hit, ControlType::ScrollView);
        auto reference = [&](Id id) { return t.alive(id) ? Ref{ id, t.node(id).mIdentity } : Ref{}; };
        const auto generation = t.generation();
        auto tip = [&](Id next) {
            const auto old = this->mTooltip;
            this->setTooltip(t, layout, next);
            if (old.mId == this->mTooltip.mId && old.mIdentity == this->mTooltip.mIdentity) return ViewRequestBits{};
            const bool open = this->mTooltip.mId != NoControl;
            auto id = open ? this->mTooltip.mId : old.mId;
            if (!open && !same(t, id, old.mIdentity)) return ViewRequestBits{};
            auto key = str(t, id, "tooltip_name");
            return key.empty() ? ViewRequestBits{} : send(t, id, logic, base, ScreenEventKind::Custom, key, open);
        };
        auto reset = [&]() {
            const auto owner = held.mOwner;
            held = {};
            if (same(t, owner.mId, owner.mIdentity)) this->paint(t, owner.mId);
        };
        if (action == WidgetAction::Tick) {
            if (held.mOwner.mId != NoControl && !active(t, held.mOwner.mId)) reset();
            if (this->mTooltip.mId != NoControl && !active(t, this->mTooltip.mId)) this->setTooltip(t, layout, NoControl);
            for (auto id : this->mWidgets) {
                this->paint(t, id);
                const auto type = t.node(id).mType;
                if (type == ControlType::Slider) {
                    sliderParts(
                        t,
                        layout,
                        id,
                        std::clamp(num(t, id, "slider_value", 0), 0., 1.),
                        this->mSwitches.mWidgetSliderVerticalGrowsUp
                    );
                } else if (type == ControlType::ScrollView) {
                    auto r = layout.result(id);
                    if (!r) continue;
                    auto& slot = this->mStates[id];
                    const bool overflow = r->mScrollExtent.x > 0 || r->mScrollExtent.y > 0;
                    const bool visible = overflow || flag(t, id, "scrollbar_always_visible");
                    auto enclosure = role(t, id, "scroll_box_and_track_panel");
                    if (enclosure != NoControl)
                        show(t, enclosure, visible);
                    else {
                        show(t, role(t, id, "scrollbar_box"), visible);
                        show(t, role(t, id, "scrollbar_track"), visible);
                    }
                    if (slot.mExtent != r->mScrollExtent) {
                        auto next = this->offset(t, layout, id);
                        if (flag(t, id, "jump_to_bottom_on_update") && r->mScrollExtent.y > slot.mExtent.y)
                            next.y = r->mScrollExtent.y;
                        slot.mExtent = r->mScrollExtent;
                        this->scroll(t, layout, id, next);
                    }
                }
            }
            if (held.mStep && now >= held.mNext && active(t, held.mOwner.mId)) {
                const auto id = held.mOwner.mId;
                held.mNext = now + std::clamp(num(t, id, "slider_timeout", .25), .02, 60.);
                base.mInputMode = held.mContact.mMode;
                base.mFromButtonId = held.mFrom;
                if (held.mContact.mMode == InputMode::Touch)
                    base.mBag.mValues[fnv1a32Hash("#touch_id")] = static_cast<std::int64_t>(held.mContact.mId);
                base.mState = ButtonState::Down;
                base.mPreviousState = ButtonState::Down;
                return this->slider(t, layout, id, base, held.mStep, false, logic);
            }
            return 0;
        }
        ViewRequestBits preliminary{};
        if (action == WidgetAction::Hover || action == WidgetAction::Leave) {
            const auto old = this->mHover;
            const auto id = action == WidgetAction::Hover ? target : NoControl;
            this->setHover(t, id);
            if (this->mSwitches.mWidgetTooltipOnHover) {
                preliminary = tip(action == WidgetAction::Hover ? ancestor(t, hit, ControlType::TooltipTrigger) : NoControl);
                if (stopped(preliminary) || generation != t.generation()) return preliminary;
            }
            if (active(t, id) && t.node(id).mType == ControlType::SelectionWheel)
                return preliminary | this->wheel(t, layout, id, base, 0, action, logic);
            if (active(t, id) && t.node(id).mType == ControlType::Slider && flag(t, id, "slider_select_on_hover")
                && old.mId != id) {
                state(t, id, "slider_selected", true);
                auto key = str(t, id, "slider_selected_button");
                if (!key.empty()) return preliminary | send(t, id, logic, base, ScreenEventKind::Button, key, true);
            } else if (
                same(t, old.mId, old.mIdentity) && old.mId != id && t.node(old.mId).mType == ControlType::Slider
                && flag(t, old.mId, "slider_select_on_hover")
            ) {
                state(t, old.mId, "slider_selected", false);
                auto key = str(t, old.mId, "slider_deselected_button");
                if (!key.empty()) return preliminary | send(t, old.mId, logic, base, ScreenEventKind::Button, key, false);
            }
            return preliminary;
        }
        if (action == WidgetAction::Wheel) {
            if (!active(t, view)) return preliminary;
            auto r = layout.result(view);
            if (!r) return preliminary;
            auto old = this->offset(t, layout, view);
            auto axis = r->mScrollExtent.y > 0 ? 1 : 0;
            auto next = old;
            auto delta = number(&base.mValue, 0);
            if (axis == 0) {
                auto x = base.mBag.mValues.find(fnv1a32Hash("#wheel_x"));
                if (x != base.mBag.mValues.end() && number(&x->second, 0) != 0) delta = number(&x->second, 0);
            }
            double amount = delta * std::clamp(num(t, view, "scroll_speed", 16), 0., 65536.);
            next[axis] -= static_cast<float>(std::clamp(amount, -1.e9, 1.e9));
            this->scroll(t, layout, view, next);
            auto value = this->offset(t, layout, view)[axis];
            if (old[axis] == value) return preliminary;
            return preliminary
                   | send(
                       t,
                       view,
                       logic,
                       base,
                       ScreenEventKind::Custom,
                       value == r->mScrollExtent[axis] ? "scrollbar.hitBottom" : "scrollbar.active",
                       static_cast<double>(value)
                   );
        }
        if (action == WidgetAction::Direction) {
            if (!active(t, target)) return preliminary;
            int delta = direction(base);
            if (!delta) return preliminary;
            switch (t.node(target).mType) {
            case ControlType::Slider: {
                auto d = std::get_if<std::string>(&base.mValue);
                const bool vertical = verticalSlider(t, target);
                if (vertical != (*d == "up" || *d == "down")) return preliminary;
                if (flag(t, target, "slider_inverted") != (vertical && this->mSwitches.mWidgetSliderVerticalGrowsUp))
                    delta = -delta;
                return preliminary | this->slider(t, layout, target, base, delta, false, logic);
            }
            case ControlType::Toggle:
            case ControlType::Dropdown: {
                Id selected{};
                if (!this->toggle(t, target, delta, selected)) return preliminary;
                return preliminary
                       | send(
                           t,
                           selected,
                           logic,
                           base,
                           ScreenEventKind::Toggle,
                           str(t, selected, "toggle_name"),
                           checked(t, selected)
                       );
            }
            case ControlType::SelectionWheel:
                return preliminary | this->wheel(t, layout, target, base, delta, action, logic);
            default:
                return preliminary;
            }
        }
        if (action == WidgetAction::Press) {
            if (!active(t, target) || held.mOwner.mId != NoControl) return preliminary;
            held.mOwner = reference(target);
            held.mPart = reference(hit);
            held.mScroll = reference(view);
            held.mContact = physicalContact;
            held.mFrom = base.mFromButtonId;
            held.mStart = base.mCursor;
            if (t.alive(view)) held.mOffset = this->offset(t, layout, view);
            this->paint(t, target);
            if (!this->mSwitches.mWidgetTooltipOnHover) {
                preliminary = tip(ancestor(t, hit, ControlType::TooltipTrigger));
                if (stopped(preliminary) || generation != t.generation()) return preliminary;
            }
            if (t.node(target).mType == ControlType::Slider) {
                held.mStep = partStep(t, target, hit, base);
                held.mNext = now + std::clamp(num(t, target, "slider_timeout", .3), .02, 60.);
                return preliminary | this->slider(t, layout, target, base, held.mStep, false, logic);
            }
            if (t.node(target).mType == ControlType::SelectionWheel)
                return preliminary | this->wheel(t, layout, target, base, 0, action, logic);
            if (target == view) {
                held.mThumb = inRole(t, hit, view, "scrollbar_box") || ancestor(t, hit, ControlType::ScrollbarBox) != NoControl;
                held.mScrollTrack = !held.mThumb
                                    && (inRole(t, hit, view, "scrollbar_track") || inRole(t, hit, view, "scrollbar_track_button")
                                        || ancestor(t, hit, ControlType::ScrollTrack) != NoControl);
                auto r = layout.result(view);
                if (!r) return preliminary;
                if (held.mScrollTrack) {
                    auto targetRect = layout.result(role(t, view, "scrollbar_track"));
                    auto port = layout.result(role(t, view, "scroll_view_port"));
                    auto thumb = layout.result(role(t, view, "scrollbar_box"));
                    if (!targetRect) targetRect = r;
                    if (!port) port = r;
                    auto axis = r->mScrollExtent.y > 0 ? 1 : 0;
                    const auto length = targetRect->mRect.mSize[axis];
                    if (length > 0) {
                        auto next = held.mOffset;
                        auto fraction = std::clamp((base.mCursor[axis] - targetRect->mRect.mOrigin[axis]) / length, 0.f, 1.f);
                        auto center = thumb
                                          ? thumb->mRect.mOrigin[axis] + thumb->mRect.mSize[axis] * .5f
                                          : targetRect->mRect.mOrigin[axis]
                                                + length * (r->mScrollExtent[axis] > 0 ? next[axis] / r->mScrollExtent[axis] : 0);
                        if (this->mSwitches.mWidgetScrollTrackPages)
                            next[axis] += (base.mCursor[axis] < center ? -1.f : 1.f) * port->mRect.mSize[axis];
                        else
                            next[axis] = fraction * r->mScrollExtent[axis];
                        this->scroll(t, layout, view, next);
                    }
                }
                if (held.mThumb || held.mScrollTrack)
                    return preliminary | send(t, view, logic, base, ScreenEventKind::Custom, "scrollbar.active", true);
            }
            return preliminary;
        }
        if (held.mOwner.mId == NoControl) return 0;
        if (physicalContact != held.mContact) return 0;
        const auto id = held.mOwner.mId;
        view = held.mScroll.mId;
        if (action == WidgetAction::Cancel || !active(t, id)) {
            reset();
            if (!this->mSwitches.mWidgetTooltipOnHover) return tip(NoControl);
            return 0;
        }
        if (action == WidgetAction::Drag) {
            if (t.node(id).mType == ControlType::Slider) {
                if (held.mStep) return 0;
                return this->slider(t, layout, id, base, 0, false, logic);
            }
            if (t.node(id).mType == ControlType::SelectionWheel) return this->wheel(t, layout, id, base, 0, action, logic);
            if (!same(t, view, held.mScroll.mIdentity) || !active(t, view)) return 0;
            auto r = layout.result(view);
            if (!r || held.mScrollTrack) return 0;
            auto delta = base.mCursor - held.mStart;
            const auto distance = std::hypot(delta.x, delta.y);
            const bool touch = base.mInputMode == InputMode::Touch
                               && (flag(t, view, "touch_mode", true) || flag(t, view, "gesture_control_enabled"));
            if (!held.mThumb && (!touch || distance < std::max(0.f, this->mSwitches.mTouchDragThreshold))) return 0;
            if (r->mScrollExtent == glm::vec2{} && !flag(t, view, "always_handle_scrolling")) return 0;
            auto next = held.mOffset - delta;
            if (held.mThumb) {
                const auto* track = layout.result(role(t, view, "scrollbar_track"));
                const auto* box = layout.result(role(t, view, "scrollbar_box"));
                if (!track) track = r;
                for (int axis = 0; axis < 2; ++axis) {
                    auto travel = track->mRect.mSize[axis] - (box ? box->mRect.mSize[axis] : 0.f);
                    next[axis] = held.mOffset[axis] + (travel > 0 ? delta[axis] * r->mScrollExtent[axis] / travel : 0.f);
                }
            }
            held.mScrollDrag = true;
            this->paint(t, id);
            this->scroll(t, layout, view, next);
            return 0;
        }
        if (action != WidgetAction::Release) return 0;
        const bool scrolling = held.mScrollDrag || held.mThumb || held.mScrollTrack;
        const bool clicked = base.mInteracted && !held.mScrollDrag;
        reset();
        ViewRequestBits result{};
        if (!this->mSwitches.mWidgetTooltipOnHover) {
            result = tip(NoControl);
            if (stopped(result) || generation != t.generation()) return result;
        }
        if (scrolling && t.alive(view))
            return result | send(t, view, logic, base, ScreenEventKind::Custom, "scrollbar.released", false);
        if (t.node(id).mType == ControlType::Slider) return result | this->slider(t, layout, id, base, 0, true, logic);
        if (!clicked) return result;
        switch (t.node(id).mType) {
        case ControlType::Button:
            return result | send(t, id, logic, base, ScreenEventKind::ButtonInteracted, str(t, id, "button_name"), true);
        case ControlType::Toggle:
        case ControlType::Dropdown: {
            Id selected{};
            if (!this->toggle(t, id, 0, selected)) return result;
            auto key = str(t, id, t.node(id).mType == ControlType::Dropdown ? "dropdown_name" : "toggle_name");
            return result | send(t, id, logic, base, ScreenEventKind::Toggle, key, checked(t, id));
        }
        case ControlType::SelectionWheel:
            return result | this->wheel(t, layout, id, base, 0, action, logic);
        default:
            return result;
        }
    }
} // namespace perlin::ui::engine::json
