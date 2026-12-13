#include "client/ui/engine/json/input/FocusNavigation.hpp"

#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/json/screens/ScreenStack.hpp"
#include "client/ui/engine/util/FiniteClamp.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

namespace perlin::ui::engine::json {
    namespace {
        constexpr std::size_t FocusDepth{ 128 };
        constexpr std::size_t MaxMappingEntries{ 1024 };
        bool flag(const ControlTree& tree, ControlIndex id, std::string_view key, bool fallback = false) {
            auto v = tree.property(id, key);
            if (auto b = std::get_if<bool>(v.scalar())) return *b;
            if (auto i = std::get_if<std::int64_t>(v.scalar())) return *i != 0;
            return fallback;
        }
        std::string_view field(const ControlTree& tree, ControlIndex id, std::string_view key) {
            const auto& fields = tree.node(id).mProperties;
            auto it = fields.find(key);
            if (it == fields.end() || !it->second.string()) return {};
            return *it->second.string();
        }
        bool focusable(const ControlTree& tree, ControlIndex id) {
            const auto inherent = tree.node(id).mComponents.test(static_cast<std::size_t>(ComponentKind::Focus));
            return flag(tree, id, "focus_enabled", inherent || !field(tree, id, "focus_identifier").empty());
        }
        bool inside(const ControlTree& tree, ControlIndex target, ControlIndex scope) {
            for (std::size_t depth{}; tree.alive(target) && depth < FocusDepth; ++depth) {
                if (target == scope) return true;
                target = tree.node(target).mParent;
            }
            return false;
        }
        bool available(const ControlTree& tree, ControlIndex target) {
            if (!tree.alive(target) || !flag(tree, target, "focus_enabled", true)) return false;
            for (std::size_t depth{}; tree.alive(target) && depth < FocusDepth; ++depth) {
                const auto& node = tree.node(target);
                if (!node.mVisible || !node.mEnabled) return false;
                if (target == tree.root()) return true;
                target = node.mParent;
            }
            return false;
        }
        std::optional<UiRect> visibleRect(const LayoutEngine& layout, ControlIndex id) {
            const auto* box = layout.result(id);
            if (!box || !box->mVisible) return {};
            UiRect r;
            for (int a{}; a < 2; ++a) {
                const auto lo = std::max(box->mRect.mOrigin[a], box->mClip.mOrigin[a]);
                const auto hi =
                    std::min(box->mRect.mOrigin[a] + box->mRect.mSize[a], box->mClip.mOrigin[a] + box->mClip.mSize[a]);
                if (!(lo < hi) || !std::isfinite(lo) || !std::isfinite(hi)) return {};
                r.mOrigin[a] = lo;
                r.mSize[a] = hi - lo;
            }
            return r;
        }
        struct Entry {
            ControlIndex mId{};
            UiRect mBox{};
            std::size_t mEnd{};
            bool mFocusable{};
        };
        class FocusOrder {
        public:
            explicit FocusOrder(const ControlTree& tree, const LayoutEngine* layout) : mSlot(tree.capacity(), NoControl) {
                struct Visit {
                    ControlIndex mId{};
                    std::size_t mDepth{};
                    bool mExit{};
                };
                std::vector<Visit> stack;
                if (tree.alive(tree.root())) stack.push_back({ tree.root(), 1, false });
                while (!stack.empty()) {
                    auto visit = stack.back();
                    stack.pop_back();
                    auto id = visit.mId;
                    if (visit.mExit) {
                        this->mOrder[this->mSlot[id]].mEnd = this->mOrder.size();
                        continue;
                    }
                    if (!tree.alive(id) || visit.mDepth > FocusDepth || this->mSlot[id] != NoControl) continue;
                    const auto& node = tree.node(id);
                    if (!node.mVisible || !node.mEnabled) continue;
                    this->mSlot[id] = static_cast<ControlIndex>(this->mOrder.size());
                    const auto rect = layout ? visibleRect(*layout, id) : std::optional<UiRect>{ UiRect{} };
                    this->mOrder.push_back({ id, rect.value_or(UiRect{}), 0, rect.has_value() && focusable(tree, id) });
                    stack.push_back({ id, visit.mDepth, true });
                    for (auto i = node.mChildren.rbegin(); i != node.mChildren.rend(); ++i)
                        stack.push_back({ *i, visit.mDepth + 1, false });
                }
            }
            [[nodiscard]] bool contains(ControlIndex parent, ControlIndex child) const {
                if (child >= this->mSlot.size() || parent >= this->mSlot.size()) return false;
                const auto start = this->mSlot[parent], index = this->mSlot[child];
                return start != NoControl && index >= start && index < this->mOrder[start].mEnd;
            }
            [[nodiscard]] ControlIndex
            find(const ControlTree& tree, std::string_view target, ControlIndex scope, bool onlyFocusable) const {
                if (target.empty() || target.size() > 1024 || scope >= this->mSlot.size() || this->mSlot[scope] == NoControl)
                    return NoControl;
                const auto begin = this->mSlot[scope];
                for (std::size_t i = begin; i < this->mOrder[begin].mEnd; ++i) {
                    const auto& e = this->mOrder[i];
                    if (onlyFocusable ? !e.mFocusable : !flag(tree, e.mId, "focus_enabled", true)) continue;
                    if (field(tree, e.mId, "focus_identifier") == target || tree.node(e.mId).mName == target) return e.mId;
                }
                return NoControl;
            }
            [[nodiscard]] ControlIndex
            spatial(ControlIndex scope, ControlIndex source, UiRect rect, int axis, float sign, bool aligned, bool wrap) const {
                if (scope >= this->mSlot.size() || this->mSlot[scope] == NoControl) return NoControl;
                const int cross = 1 - axis;
                const auto origin = rect.mOrigin + rect.mSize * .5f;
                ControlIndex best = NoControl;
                std::tuple<int, double, double> bestRank{};
                const auto begin = this->mSlot[scope];
                for (std::size_t n = begin; n < this->mOrder[begin].mEnd; ++n) {
                    const auto& item = this->mOrder[n];
                    if (item.mId == source || !item.mFocusable) continue;
                    const auto center = item.mBox.mOrigin + item.mBox.mSize * .5f;
                    const double forward = (center[axis] - origin[axis]) * sign,
                                 lateral = std::abs(center[cross] - origin[cross]);
                    if (!wrap && forward <= 0.) continue;
                    const auto overlap =
                        std::min(rect.mOrigin[cross] + rect.mSize[cross], item.mBox.mOrigin[cross] + item.mBox.mSize[cross])
                        - std::max(rect.mOrigin[cross], item.mBox.mOrigin[cross]);
                    const auto score = std::tuple{ aligned && overlap <= 0.f ? 1 : 0,
                                                   wrap ? center[axis] * sign : forward * forward + lateral * lateral,
                                                   lateral };
                    if (best == NoControl || score < bestRank) {
                        bestRank = score;
                        best = item.mId;
                    }
                }
                return best;
            }
            std::vector<Entry> mOrder{};

        private:
            std::vector<ControlIndex> mSlot{};
        };
        std::string_view mapping(const DefValue& record, std::string_view id, std::string_view key) {
            const auto identifier = record.get("focus_identifier");
            if (identifier.string() && *identifier.string() != id) return {};
            auto value = record.get(key);
            return value.string() ? std::string_view(*value.string()) : std::string_view{};
        }
        std::string_view explicitLink(const ControlTree& tree, ControlIndex id, std::string_view key, ControlIndex boundary) {
            if (const auto direct = field(tree, id, key); !direct.empty()) return direct;
            auto identifier = field(tree, id, "focus_identifier");
            if (identifier.empty()) identifier = tree.node(id).mName;
            std::size_t work{};
            auto owner = id;
            for (std::size_t depth{}; tree.alive(owner) && depth < FocusDepth; ++depth) {
                const auto v = tree.property(owner, "focus_mapping");
                if (v.array()) {
                    for (const auto& record : *v.array()) {
                        if (++work > MaxMappingEntries) return {};
                        const auto link = mapping(record, identifier, key);
                        if (!link.empty()) return link;
                    }
                } else if (v.object()) {
                    auto link = mapping(v, identifier, key);
                    if (!link.empty()) return link;
                }
                if (owner == boundary) break;
                owner = tree.node(owner).mParent;
            }
            return {};
        }
    } // namespace
    FocusNavigation::FocusNavigation(UiBehaviourSwitches switches) : mSwitches(switches) {
    }
    ControlIndex FocusNavigation::current(const ControlTree& tree) const {
        auto id = this->mCurrent.mIndex;
        return this->mOwner == &tree && tree.alive(id) && tree.node(id).mIdentity == this->mCurrent.mSerial && available(tree, id)
                   ? id
                   : NoControl;
    }
    bool FocusNavigation::select(ControlTree& tree, ControlIndex id) {
        if (this->mOwner != &tree) {
            this->mOwner = &tree;
            this->mCurrent = {};
            this->mLast.clear();
        }
        const auto old = this->mCurrent.mIndex;
        if (tree.alive(old) && tree.node(old).mIdentity == this->mCurrent.mSerial) {
            if (old == id) return true;
            tree.setBagValue(old, "#focused", DefValue(UiValue{ false }));
            if (flag(tree, old, "reset_on_focus_lost"))
                for (auto& mem : this->mLast)
                    if (mem.mChild.mIndex == old && mem.mChild.mSerial == this->mCurrent.mSerial) mem = {};
        }
        this->mCurrent = {};
        if (!tree.alive(id)) return id == NoControl;
        this->mCurrent = { id, tree.node(id).mIdentity };
        tree.setBagValue(id, "#focused", DefValue(UiValue{ true }));
        this->mLast.resize(tree.capacity());
        auto p = tree.node(id).mParent;
        for (std::size_t depth{}; tree.alive(p) && depth < FocusDepth; ++depth) {
            if (flag(tree, p, "use_last_focus")) this->mLast[p] = { tree.node(p).mIdentity, this->mCurrent };
            p = tree.node(p).mParent;
        }
        return true;
    }
    void FocusNavigation::restoreSelection(ControlTree& tree, ControlIndex index) {
        if (available(tree, index)) this->select(tree, index);
    }
    bool FocusNavigation::set(ControlTree& tree, ControlIndex id) {
        if (id != NoControl && (!available(tree, id) || !focusable(tree, id))) return false;
        return this->select(tree, id);
    }
    bool FocusNavigation::named(ControlTree& tree, std::string_view name) {
        const auto id = FocusOrder(tree, nullptr).find(tree, name, tree.root(), false);
        return id != NoControl && this->select(tree, id);
    }
    bool FocusNavigation::refocus(ControlTree& tree, const LayoutEngine& layout, ControlIndex scope) {
        const auto boundary = scope == NoControl ? tree.root() : scope;
        const auto id = this->current(tree);
        if (id != NoControl && inside(tree, id, boundary) && visibleRect(layout, id)) return true;
        FocusOrder order(tree, &layout);
        ControlIndex best = NoControl;
        std::int64_t priority{};
        for (const auto& e : order.mOrder)
            if (e.mFocusable && order.contains(boundary, e.mId)) {
                const auto value = tree.property(e.mId, "default_focus_precedence");
                auto n = std::get_if<std::int64_t>(value.scalar());
                const auto rank = n ? *n : 0;
                if (best == NoControl || (this->mSwitches.mFocusHighestPrecedence ? rank > priority : rank < priority)) {
                    best = e.mId;
                    priority = rank;
                }
            }
        this->select(tree, this->restore(tree, layout, NoControl, best, boundary));
        return best != NoControl;
    }
    ControlIndex FocusNavigation::restore(
        const ControlTree& tree, const LayoutEngine& layout, ControlIndex from, ControlIndex target, ControlIndex scope
    ) const {
        if (!this->mSwitches.mFocusRestoreLast || this->mOwner != &tree || !tree.alive(target) || target == scope) return target;
        auto p = tree.node(target).mParent;
        auto result = target;
        for (std::size_t depth{}; tree.alive(p) && depth < FocusDepth; ++depth) {
            if (p < this->mLast.size() && !inside(tree, from, p) && flag(tree, p, "use_last_focus")) {
                const auto& m = this->mLast[p];
                auto child = m.mChild.mIndex;
                if (m.mContainer == tree.node(p).mIdentity && tree.alive(child) && tree.node(child).mIdentity == m.mChild.mSerial
                    && inside(tree, child, p) && available(tree, child) && focusable(tree, child) && visibleRect(layout, child))
                    result = child;
            }
            if (p == scope) break;
            p = tree.node(p).mParent;
        }
        return result;
    }
    std::string_view FocusNavigation::direction(std::uint32_t id) {
        constexpr std::array<std::string_view, 4> Names{ "up", "down", "left", "right" };
        constexpr std::array Keys{ fnv1a32Hash("button.menu_up"),
                                   fnv1a32Hash("button.menu_down"),
                                   fnv1a32Hash("button.menu_left"),
                                   fnv1a32Hash("button.menu_right") };
        constexpr std::array Focus{ fnv1a32Hash("button.focus_up"),
                                    fnv1a32Hash("button.focus_down"),
                                    fnv1a32Hash("button.focus_left"),
                                    fnv1a32Hash("button.focus_right") };
        for (std::size_t i{}; i < Keys.size(); ++i)
            if (Keys[i] == id || Focus[i] == id) return Names[i];
        return {};
    }
    bool FocusNavigation::move(ControlTree& tree, const LayoutEngine& layout, std::uint32_t mappedId, ControlIndex scope) {
        const auto boundary = scope == NoControl ? tree.root() : scope;
        const auto name = FocusNavigation::direction(mappedId);
        if (name.empty()) return false;
        const auto id = this->current(tree);
        const auto box = visibleRect(layout, id);
        if (!tree.alive(id) || !inside(tree, id, boundary) || !box) return this->refocus(tree, layout, boundary);
        const auto axis = name == "left" || name == "right" ? 0 : 1;
        const auto sign = name == "left" || name == "up" ? -1.f : 1.f;
        const auto suffix = std::string(name);
        const auto modeKey = "focus_navigation_mode_" + suffix;
        const auto changeKey = "focus_change_" + suffix;
        const auto link = explicitLink(tree, id, changeKey, boundary);
        if (link == "FOCUS_OVERRIDE_STOP") return false;
        FocusOrder order(tree, &layout);
        const auto allowed = [&](ControlIndex candidate, ControlIndex ancestor) {
            if (!order.contains(boundary, candidate)) return false;
            if (this->mSwitches.mFocusExplicitMayEscape) return true;
            for (std::size_t depth{}; order.contains(boundary, ancestor) && depth < FocusDepth; ++depth) {
                const auto mode = field(tree, ancestor, modeKey);
                if ((mode == "contained" || mode == "stop" || mode == "custom") && !order.contains(ancestor, candidate))
                    return false;
                ancestor = tree.node(ancestor).mParent;
            }
            return true;
        };
        ControlIndex explicitId = NoControl;
        if (!link.empty()) {
            auto container = id == boundary ? id : tree.node(id).mParent;
            for (std::size_t depth{}; order.contains(boundary, container) && depth < FocusDepth; ++depth) {
                explicitId = order.find(tree, link, container, true);
                if (explicitId != NoControl) break;
                container = tree.node(container).mParent;
            }
            if (explicitId != NoControl && !allowed(explicitId, tree.node(id).mParent)) explicitId = NoControl;
        }
        if (explicitId != NoControl) return explicitId != id && this->set(tree, explicitId);
        const bool aligned = this->mSwitches.mFocusPreferAligned && flag(tree, id, "focus_magnet_enabled", true);
        const bool itemWrap = flag(tree, id, "focus_wrap_enabled");
        auto container = id == boundary ? id : tree.node(id).mParent;
        for (std::size_t depth{}; order.contains(boundary, container) && depth < FocusDepth; ++depth) {
            const auto mode = field(tree, container, modeKey);
            const bool wrap = flag(tree, container, "focus_wrap_enabled")
                              || (itemWrap && (container == boundary || flag(tree, container, "focus_container")));
            if (container == boundary || mode == "contained" || mode == "stop" || mode == "custom" || wrap) {
                auto next = order.spatial(container, id, *box, axis, sign, aligned, false);
                if (next == NoControl) {
                    if (mode == "custom") {
                        auto custom = field(tree, container, "focus_container_custom_" + suffix);
                        if (custom.empty()) custom = field(tree, container, "custom_" + suffix);
                        next = order.find(tree, custom, boundary, true);
                        if (next != NoControl && !allowed(next, tree.node(container).mParent)) next = NoControl;
                    } else if (mode != "stop" && (wrap || (mode == "contained" && this->mSwitches.mFocusContainedWrap)))
                        next = order.spatial(container, id, *box, axis, sign, aligned, true);
                }
                if (next != NoControl) {
                    next = this->restore(tree, layout, id, next, boundary);
                    return next != id && this->set(tree, next);
                }
                if (mode == "contained" || mode == "custom" || mode == "stop") return false;
            }
            container = tree.node(container).mParent;
        }
        return false;
    }
    glm::vec2 FocusNavigation::cursor(
        const GamepadCursor& event, const UiFrameInputs& frame, const ScreenPolicy& policy, glm::vec2 current,
        const UiBehaviourSwitches& switches
    ) {
        constexpr float Limit{ 16777216.f };
        const double scale = std::isfinite(frame.mGuiScale) && frame.mGuiScale > 0.f ? frame.mGuiScale : 1.;
        glm::vec2 limit{};
        for (int a{}; a < 2; ++a) {
            limit[a] = static_cast<float>(std::min<double>(Limit, frame.mExtent[a] ? (frame.mExtent[a] - 1) / scale : 0.));
            current[a] = finiteClamp(current[a], 0.f, 0.f, limit[a]);
        }
        if (!policy.mGamepadCursor || !std::isfinite(event.mDeflection.x) || !std::isfinite(event.mDeflection.y)) return current;
        auto stick = event.mDeflection;
        const double length = std::hypot(static_cast<double>(stick.x), static_cast<double>(stick.y));
        const auto deadzone = finiteClamp(switches.mGamepadCursorDeadzone, .15f, 0.f, .99f);
        if (length <= deadzone)
            stick = {};
        else {
            const auto magnitude = (std::min(1., length) - deadzone) / (1. - deadzone);
            stick = { static_cast<float>(stick.x / length * magnitude), static_cast<float>(stick.y / length * magnitude) };
        }
        if (policy.mDeflection && switches.mGamepadDeflectionAbsolute) return (stick + glm::vec2(1.f)) * .5f * limit;
        const auto speed = finiteClamp(switches.mGamepadCursorSpeed, 320.f, 0.f, 10000.f);
        const auto seconds = finiteClamp(frame.mDeltaSeconds, 0.f, 0.f, .25f);
        current += stick * speed * seconds;
        return { std::clamp(current.x, 0.f, limit.x), std::clamp(current.y, 0.f, limit.y) };
    }
} // namespace perlin::ui::engine::json
