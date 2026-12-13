#include "client/ui/engine/json/controls/EditProjection.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <variant>
namespace perlin::ui::engine::json {
    namespace {
        ControlIndex childPath(const ControlTree& tree, ControlIndex parent, std::string_view path) {
            constexpr std::size_t MaxPath{ 1024 };
            if (path.empty() || path.size() > MaxPath) return NoControl;
            while (!path.empty()) {
                const auto slash = path.find('/');
                const auto part = path.substr(0, slash);
                if (part != "." && !part.empty()) {
                    const auto& children = tree.node(parent).mChildren;
                    auto it = std::ranges::find_if(children, [&](auto child) {
                        return tree.alive(child) && tree.node(child).mName == part;
                    });
                    if (it == children.end()) return NoControl;
                    parent = *it;
                }
                if (slash == path.npos) break;
                path.remove_prefix(slash + 1);
            }
            return parent;
        }
    } // namespace
    EditChildren editChildren(const ControlTree& tree, ControlIndex edit) {
        if (!tree.alive(edit) || tree.node(edit).mType != ControlType::EditBox) return {};
        auto target = [&](std::string_view key) {
            const auto value = tree.property(edit, key);
            return value.string() ? childPath(tree, edit, *value.string()) : NoControl;
        };
        return { target("text_control"), target("place_holder_control") };
    }
    std::optional<EditProjection> editProjection(const ControlTree& tree, ControlIndex label) {
        if (!tree.alive(label)) return {};
        for (auto parent = tree.node(label).mParent; tree.alive(parent); parent = tree.node(parent).mParent) {
            const auto& node = tree.node(parent);
            if (node.mType != ControlType::EditBox) continue;
            const auto value = node.mBag.find("#edit_display_text");
            if (value == node.mBag.end() || !value->second.string()) return {};
            auto children = editChildren(tree, parent);
            if (label != children.mText && label != children.mPlaceholder) return {};
            EditProjection result{ parent, *value->second.string() };
            result.mPlaceholder = label != children.mText;
            auto field = [&](std::string_view key) -> const UiValue* {
                const auto it = node.mBag.find(key);
                return it == node.mBag.end() ? nullptr : it->second.scalar();
            };
            auto offset = [&](std::string_view key) {
                auto n = std::get_if<std::int64_t>(field(key));
                return n ? static_cast<std::size_t>(
                               std::clamp<std::int64_t>(*n, 0, static_cast<std::int64_t>(result.mDisplay.size()))
                           )
                         : 0U;
            };
            result.mCaret = offset("#edit_caret");
            result.mAnchor = offset("#edit_anchor");
            if (auto selected = std::get_if<bool>(field("#edit_selected"))) result.mSelected = *selected;
            return result;
        }
        return {};
    }
} // namespace perlin::ui::engine::json
