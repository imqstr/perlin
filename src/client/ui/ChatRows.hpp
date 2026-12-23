#pragma once

#include "client/systems/model/HudState.hpp"
#include "client/ui/JsonUi.hpp"
#include "client/ui/UiExpr.hpp"
#include <jsonui/detail/UiLayout.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace perlin::ui {
    // Perlin owns chat scrolling and wrapping. Keep the pack's conditional rows
    // so JSONUI can resolve their visibility and geometry before text is wrapped.
    // The source tree is discarded after moving its selected children.
    inline std::shared_ptr<const Node> TakeChatRows(Node& message) {
        auto root = std::make_shared<Node>();
        root->type = "panel";
        const auto collect = [&](const auto& self, Node& parent) -> void {
            for (auto& child : parent.children) {
                const auto* visible = child->props.Find("visible");
                const bool image = child->type == "panel" && visible && !visible->BoolOr(true) &&
                                   child->children.size() == 1 && child->children.front()->type == "image";
                const auto* text = child->props.Find("text");
                const bool label = child->type == "label" && text && text->StringOrEmpty().starts_with("#") &&
                                   text->StringOrEmpty() != "#text" && text->StringOrEmpty() != "#chat_text";
                const auto* box = child->props.Find("text_box_name");
                const bool typesInChat =
                    child->type == "edit_box" && box && box->StringOrEmpty() == "#message_text_box";
                if ((image || label || typesInChat) && !ChatVisibilityRules(child->bindings).empty()) {
                    // The host supplies one message at a time outside the chat grid.
                    for (auto& binding : child->bindings) {
                        const auto* collection = binding.Find("binding_collection_name");
                        if (collection && collection->StringOrEmpty() == "chat_text_grid")
                            binding.Set("binding_type", json::Value(std::string("global")));
                    }
                    root->children.push_back(std::move(child));
                } else if (child->type == "panel" || child->name == "chat_background") {
                    self(self, *child);
                }
            }
        };
        collect(collect, message);
        return root->children.empty() ? nullptr : root;
    }

    struct ChatRow {
        ChatImage image;
        std::string text, tooltip, command;
        size_t begin = 0, end = 0;
        bool centered = false;
    };

    namespace chat_detail {
        inline ChatRow ResolveLabel(const jsonui::engine::LNode& label) {
            ChatRow result;
            result.text = label.text;
            result.centered = label.Str("text_alignment") == "center";
            // HoverPack performs its own decoding in view bindings. Validate the
            // resulting span against the displayed UTF-8 bytes before wrapping.
            const auto field = [&](const char* key) -> std::string_view {
                const auto* value = label.bag.Find(key);
                return value ? value->StringOrEmpty() : std::string_view{};
            };
            const auto lead = field("#hp_lead"), hoverText = field("#hp_text");
            if (hoverText.empty() || !result.text.starts_with(lead) ||
                !std::string_view(result.text).substr(lead.size()).starts_with(hoverText))
                return result;
            result.begin = lead.size();
            result.end = lead.size() + hoverText.size();
            const auto enabled = [&](const char* key) {
                const auto* value = label.bag.Find(key);
                return value && value->BoolOr(false);
            };
            if (enabled("#hp_has_hover"))
                result.tooltip = field("#hp_hover");
            const auto command = field("#hp_command");
            if (enabled("#hp_has_command") && command.starts_with('/') && command.size() > 1 &&
                command.find_first_of("\r\n") == std::string_view::npos && !command.contains('\0'))
                result.command = command;
            return result;
        }

        inline std::string HoverText(const jsonui::engine::LNode& control) {
            if (const auto* text = control.bag.Find("#hover_text"); text && !text->StringOrEmpty().empty())
                return std::string(text->StringOrEmpty());
            for (const auto& kid : control.kids)
                if (auto text = HoverText(*kid); !text.empty())
                    return text;
            return {};
        }

        // An edit box over a line that writes into the chat's own text box makes the line a button.
        // A line break in its text sends the command.
        inline void ResolveTypedCommand(const jsonui::engine::LNode& box, ChatRow& row) {
            for (const auto& kid : box.kids) {
                const std::string_view text = kid->text;
                const size_t end = text.find_first_of("\r\n");
                if (kid->id == box.Str("text_control") && text.starts_with('/') && end > 1 &&
                    end != std::string_view::npos) {
                    row.command = text.substr(0, end);
                    row.tooltip = HoverText(box);
                    row.begin = 0;
                    row.end = row.text.size();
                }
            }
        }
    }

    inline ChatRow ResolveChatRow(const Node& root, const std::string& message, float width) {
        struct MessageBindings : jsonui::engine::UiData {
            const std::string& text;
            explicit MessageBindings(const std::string& message) : text(message) {}
            bool Global(const std::string& name, json::Value& out) const override {
                if (name != "#text" && name != "#chat_text")
                    return false;
                out = json::Value(text);
                return true;
            }
        };
        constexpr float rowHeight = 9.0f;
        const auto layout =
            jsonui::engine::EvaluateTree(root, MessageBindings(message), {}, width, rowHeight);
        for (const auto& panel : layout->kids) {
            if (!panel->visible)
                continue;
            if (panel->IsLabel() && !panel->text.empty()) {
                auto row = chat_detail::ResolveLabel(*panel);
                for (const auto& box : layout->kids)
                    if (box->visible && box->type == "edit_box" && row.command.empty())
                        chat_detail::ResolveTypedCommand(*box, row);
                return row;
            }
            if (panel->kids.empty())
                continue;
            const auto& image = *panel->kids.front();
            const auto texture = image.Str("texture");
            // Inline icons and badges must not replace the message.
            if (image.visible && image.paint && !texture.empty() && texture.front() != '#' &&
                texture.front() != '$' && image.w == panel->w && image.w > 0 && image.h > 0)
                return {.image = {texture, image.ax, image.ay, image.w, image.h, image.alpha}};
        }
        return {};
    }
}
