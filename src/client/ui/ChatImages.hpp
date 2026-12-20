#pragma once

#include "client/systems/model/HudState.hpp"
#include "client/ui/JsonUi.hpp"
#include "client/ui/UiExpr.hpp"
#include <jsonui/detail/UiLayout.hpp>

namespace perlin::ui {
    // Perlin owns chat scrolling and wrapping. Keep the pack's conditional image rows
    // so JSONUI can resolve their visibility and geometry before text is wrapped.
    inline std::shared_ptr<const Node> TakeChatImages(Node& message) {
        auto root = std::make_shared<Node>();
        root->type = "panel";
        const auto collect = [&](const auto& self, Node& parent) -> void {
            for (auto& child : parent.children) {
                if (child->type != "panel" && child->name != "chat_background")
                    continue;
                const auto* visible = child->props.Find("visible");
                if (child->type == "panel" && visible && !visible->BoolOr(true) &&
                    child->children.size() == 1 && child->children.front()->type == "image" &&
                    !ChatVisibilityRules(child->bindings).empty()) {
                    // The host supplies one message at a time outside the chat grid.
                    for (auto& binding : child->bindings) {
                        const auto* collection = binding.Find("binding_collection_name");
                        if (collection && collection->StringOrEmpty() == "chat_text_grid")
                            binding.Set("binding_type", json::Value(std::string("global")));
                    }
                    root->children.push_back(std::move(child));
                } else {
                    self(self, *child);
                }
            }
        };
        collect(collect, message);
        return root->children.empty() ? nullptr : root;
    }

    inline ChatImage ResolveChatImage(const Node& root, const std::string& message, float width) {
        struct Row : jsonui::engine::UiData {
            const std::string& text;
            explicit Row(const std::string& message) : text(message) {}
            bool Global(const std::string& name, json::Value& out) const override {
                if (name != "#text" && name != "#chat_text")
                    return false;
                out = json::Value(text);
                return true;
            }
        };
        const auto layout = jsonui::engine::EvaluateTree(root, Row(message), {}, width, 9);
        for (const auto& panel : layout->kids) {
            if (!panel->visible || panel->kids.empty())
                continue;
            const auto& image = *panel->kids.front();
            const auto texture = image.Str("texture");
            // Inline icons and badges must not replace the message.
            if (image.visible && image.paint && !texture.empty() && texture.front() != '#' &&
                texture.front() != '$' && image.w == panel->w && image.w > 0 && image.h > 0)
                return {texture, image.ax, image.ay, image.w, image.h, image.alpha};
        }
        return {};
    }
}
