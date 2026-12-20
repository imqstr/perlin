#pragma once
#include "jsonui/detail/JsonUi.hpp"
#include <unordered_map>

namespace perlin::ui {
    // Precompute which alternative form panels can stay unexpanded. A panel
    // referenced from another route is still a data source when invisible.
    inline void PrepareFormRoutes(jsonui::engine::Node& root) {
        using jsonui::engine::Node;
        for (auto& panel : root.children)
            panel->deferDisabledPanel = false;
        const auto walk = [](auto& self, const Node& n, auto& visit) -> void {
            visit(n);
            for (auto& c : n.children)
                self(self, *c, visit);
            if (n.gridTemplate)
                self(self, *n.gridTemplate, visit);
            for (auto& f : n.factoryControls)
                if (f.second)
                    self(self, *f.second, visit);
        };
        // Resolve siblings locally. A global reference from within the
        // panel itself does not require keeping it alive when disabled.
        const Node* owner = nullptr;
        std::unordered_map<std::string, const Node*> sources;
        bool dynamic = false;
        auto references = [&](const Node& n) {
            for (auto& b : n.bindings) {
                const auto* source = b.Find("source_control_name");
                if (!source || source->StringOrEmpty().empty())
                    continue;
                if (auto* sibling = b.Find("resolve_sibling_scope");
                    sibling && sibling->BoolOr(false) && &n != owner)
                    continue;
                const auto& name = source->StringOrEmpty();
                if (name.find_first_of("($#@/") != std::string::npos)
                    dynamic = true;
                auto [it, added] = sources.try_emplace(name, owner);
                if (!added && it->second != owner)
                    it->second = nullptr;
            }
        };
        references(root);
        for (auto& child : root.children) {
            owner = child.get();
            walk(walk, *child, references);
        }
        if (dynamic)
            return;
        for (auto& panel : root.children) {
            const auto& p = panel->props;
            if (!p.Find("visible") || p.Find("visible")->BoolOr(true) || !p.Find("enabled") ||
                p.Find("enabled")->BoolOr(true) || !panel->factoryControls.empty() || panel->gridTemplate)
                continue;
            bool title = false, visibility = false, enabled = false, independent = true;
            for (auto& b : panel->bindings) {
                if (b.Find("source_control_name"))
                    independent = false;
                if (auto* name = b.Find("binding_name"))
                    title |= name->StringOrEmpty() == "#title_text";
                if (auto* target = b.Find("target_property_name")) {
                    visibility |= target->StringOrEmpty() == "#visible";
                    enabled |= target->StringOrEmpty() == "#enabled";
                }
            }
            if (!title || !visibility || !enabled || !independent)
                continue;
            auto check = [&](const Node& n) {
                const auto it = sources.find(n.name);
                if (it != sources.end() && it->second != panel.get())
                    independent = false;
            };
            for (auto& child : panel->children)
                walk(walk, *child, check);
            panel->deferDisabledPanel = independent;
        }
    }

    inline void WarmFormFactories(jsonui::engine::UiLibrary& library, jsonui::engine::Node& tree,
                                  jsonui::engine::BuildReport& report) {
        using jsonui::engine::Node;
        // The first form should not have to compile its factory on the render thread.
        const auto prepare = [&](const auto& self, Node& n) -> void {
            for (auto& f : n.factoryControls) {
                if (f.first != "long_form" && f.first != "custom_form")
                    continue;
                auto panel = f.second;
                if (!panel && f.deferred)
                    panel = CompileFactory(library, *f.deferred, report);
                if (panel && f.first == "long_form")
                    PrepareFormRoutes(*panel);
            }
            for (auto& child : n.children)
                self(self, *child);
        };
        prepare(prepare, tree);
    }
}
