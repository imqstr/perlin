#include "client/ui/engine/json/input/InputScene.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/draw/BatchVisibility.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/input/WidgetStateArt.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include "client/ui/engine/util/SaturatedLayerSum.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <string_view>
#include <variant>
#include <vector>
namespace perlin::ui::engine::json {
    bool inputFlag(const ControlTree& tree, ControlIndex id, std::string_view key, bool fallback) {
        auto field = tree.property(id, key);
        auto b = std::get_if<bool>(field.scalar());
        return b ? *b : fallback;
    }
    bool inputAvailable(const ControlTree& tree, ControlIndex id) {
        if (!tree.alive(id)) return false;
        for (; id != NoControl; id = tree.node(id).mParent)
            if (!tree.node(id).mVisible || !tree.node(id).mEnabled) return false;
        return true;
    }
    bool inputDescendant(const ControlTree& tree, ControlIndex id, ControlIndex ancestor) {
        for (; tree.alive(id); id = tree.node(id).mParent)
            if (id == ancestor) return true;
        return false;
    }
    void InputScene::prepare(
        const ControlTree& tree, const LayoutEngine& layout, const UiFrameInputs& frame, const UiBehaviourSwitches&
    ) {
        this->mTargets.clear();
        this->mListeners.clear();
        this->mModal = NoControl;
        if (!tree.alive(tree.root())) return;
        struct Entry {
            ControlIndex mId{};
            std::int64_t mLayer{};
            bool mShown{ true };
            bool mEnabled{ true };
        };
        std::vector<Entry> pending{
            { tree.root(), 0 }
        },
            ordered;
        while (!pending.empty()) {
            auto item = pending.back();
            pending.pop_back();
            const auto& n = tree.node(item.mId);
            if (!n.mVisible || (!n.mEnabled && !drawsLockedState(n))) continue;
            item.mEnabled &= n.mEnabled;
            const auto* geometry = layout.result(item.mId);
            const bool subtree = item.mShown && draw::batchSubtree(n, geometry);
            item.mShown = subtree && draw::batchEntry(*geometry);
            item.mLayer = saturatedLayerSum(item.mLayer, n.mLayer);
            ordered.push_back(item);
            for (auto it = n.mChildren.rbegin(); it != n.mChildren.rend(); ++it)
                pending.push_back({ *it, item.mLayer, subtree, item.mEnabled });
        }
        std::stable_sort(ordered.begin(), ordered.end(), [](const Entry& a, const Entry& b) { return a.mLayer < b.mLayer; });
        for (const auto item : ordered) {
            const auto id = item.mId;
            const auto& n = tree.node(id);
            const bool listener = n.mProperties.contains("button_mappings") || inputFlag(tree, id, "always_listen_to_input");
            if (item.mEnabled && listener) this->mListeners.push_back(id);
            const auto* box = layout.result(id);
            if (!item.mShown || !box || frame.mExtent.x == 0 || frame.mExtent.y == 0
                || !visibleGeometry(box->mRect, box->mClip, 0.f))
                continue;
            if (!item.mEnabled) {
                if (drawsLockedState(n)) this->mTargets.push_back(id);
                continue;
            }
            if (inputFlag(tree, id, "modal")) this->mModal = id;
            if (listener || n.mComponents.test(static_cast<std::size_t>(ComponentKind::Input))
                || n.mComponents.test(static_cast<std::size_t>(ComponentKind::TooltipTrigger))
                || inputFlag(tree, id, "always_handle_pointer") || inputFlag(tree, id, "hover_enabled"))
                this->mTargets.push_back(id);
        }
    }
    bool InputScene::admits(const ControlTree& tree, ControlIndex id) const {
        return inputAvailable(tree, id) && (this->mModal == NoControl || inputDescendant(tree, id, this->mModal));
    }
    PointerHit InputScene::hit(const ControlTree& tree, const LayoutEngine& layout, glm::vec2 point, InputMode mode) const {
        PointerHit hit;
        if (!std::isfinite(point.x) || !std::isfinite(point.y)) return hit;
        const auto contains = [&](const UiRect& rect) {
            return point.x >= rect.mOrigin.x && point.y >= rect.mOrigin.y && point.x < rect.mOrigin.x + rect.mSize.x
                   && point.y < rect.mOrigin.y + rect.mSize.y;
        };
        for (auto it = this->mTargets.rbegin(); it != this->mTargets.rend(); ++it) {
            const auto id = *it;
            const auto* box = layout.result(id);
            if (!box || !contains(box->mRect) || !contains(box->mClip)
                || (this->mModal != NoControl && !inputDescendant(tree, id, this->mModal)))
                continue;
            if (mode == InputMode::Touch) {
                bool prevented{};
                for (auto p = id; tree.alive(p); p = tree.node(p).mParent)
                    prevented |= inputFlag(tree, p, "prevent_touch_input");
                if (prevented) continue;
            }
            if (!inputAvailable(tree, id)) {
                if (hit.mLocked == NoControl && inputFlag(tree, id, "hover_enabled", true)) hit.mLocked = id;
                continue;
            }
            hit.mTarget = id;
            break;
        }
        return hit;
    }
} // namespace perlin::ui::engine::json
