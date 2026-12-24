#pragma once
#include "client/systems/mods/PresentationOverrides.hpp"
#include "client/ui/Scene.hpp"
#include <algorithm>

namespace perlin::ui {
    static_assert(mods::kSceneThemes.size() == static_cast<size_t>(ui::Theme::Server) + 1);

    inline void ApplyWidgetOverrides(Scene& scene, const mods::WidgetOverrides& overrides) {
        auto theme = mods::kSceneThemes[static_cast<size_t>(scene.theme)];
        auto apply = [&](auto& self, std::vector<ui::SceneNode>& nodes) -> void {
            std::erase_if(nodes, [&](ui::SceneNode& node) {
                if (!node.id.empty()) {
                    for (const auto& [plugin, rules] : overrides.owners)
                        for (const auto& patch : rules) {
                            if (patch.id != node.id || (patch.theme != "*" && patch.theme != theme))
                                continue;
                            if (patch.hidden)
                                return true;
                            node.x += patch.dx;
                            node.y += patch.dy;
                            if (!patch.text.empty() &&
                                (node.kind == ui::SceneNode::Text || node.kind == ui::SceneNode::Label)) {
                                node.runs.resize(1);
                                node.runs[0].text = patch.text;
                                node.runs[0].colored.clear();
                            }
                        }
                }
                if (!node.children.empty())
                    self(self, node.children);
                return false;
            });
        };
        apply(apply, scene.nodes);
        for (auto& [key, nodes] : scene.lists)
            apply(apply, nodes);
    }
}
