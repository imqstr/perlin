#pragma once
#include "util/JsonValue.hpp"
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace perlin::ui {
    struct FormButton {
        std::string text;
        std::string imageType, imageData, kind;
    };

    inline bool SelectableFormRow(const FormButton& row) {
        return row.kind.empty() || row.kind == "button";
    }

    inline std::optional<int> ParseFormIndex(std::string_view input) {
        int index = -1;
        if (input.empty())
            return std::nullopt;
        const auto result = std::from_chars(input.data(), input.data() + input.size(), index);
        if (result.ec != std::errc{} || result.ptr != input.data() + input.size() || index < 0)
            return std::nullopt;
        return index;
    }

    inline bool SelectRadio(std::string_view command, std::unordered_map<std::string, int>& selection) {
        if (!command.starts_with("radio:"))
            return false;
        command.remove_prefix(6);
        const size_t split = command.find(':');
        if (split == std::string_view::npos || split + 1 == command.size())
            return false;
        const auto index = ParseFormIndex(command.substr(0, split));
        if (!index)
            return false;
        selection.insert_or_assign(std::string(command.substr(split + 1)), *index);
        return true;
    }

    inline std::optional<int> FormButtonResponse(const std::vector<FormButton>& rows, int index) {
        if (index < 0 || static_cast<size_t>(index) >= rows.size() || !SelectableFormRow(rows[index]))
            return std::nullopt;
        int response = 0;
        for (int i = 0; i < index; ++i)
            if (SelectableFormRow(rows[i]))
                ++response;
        return response;
    }

    // The scene hit target represents a pointer action, not a global controller event.
    inline bool PointerButtonMapping(const json::Value& mapping) {
        if (!mapping.IsObject())
            return false;
        if (const auto* ignored = mapping.Find("ignored"); ignored && ignored->BoolOr(false))
            return false;
        if (const auto* from = mapping.Find("from_button_id");
            from && from->IsString() && from->StringOrEmpty().starts_with("button.controller_"))
            return false;
        if (const auto* mode = mapping.Find("input_mode_condition");
            mode && mode->IsString() &&
            (mode->StringOrEmpty() == "gamepad" || mode->StringOrEmpty().starts_with("gamepad_and_")))
            return false;
        return true;
    }
}
