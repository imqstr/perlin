#pragma once
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
namespace perlin::ui::engine::json {
    inline bool drawsLockedState(const ControlNode& node) {
        const auto& properties = node.mProperties;
        if (node.mType == ControlType::Button) return properties.contains("locked_control");
        if (node.mType != ControlType::Toggle && node.mType != ControlType::Dropdown) return false;
        return properties.contains("checked_locked_control") || properties.contains("unchecked_locked_control")
               || properties.contains("checked_locked_hover_control") || properties.contains("unchecked_locked_hover_control");
    }
} // namespace perlin::ui::engine::json
