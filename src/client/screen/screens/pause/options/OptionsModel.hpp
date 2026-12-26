#pragma once

#include "client/systems/i18n/Lang.hpp"
#include "SettingsPanel.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace perlin::screen {
    namespace options_detail {
        constexpr int PageKey(int view, int page) {
            constexpr int kPageStride = 100;
            return view * kPageStride + page;
        }

        inline std::string Percent(float v) {
            return std::to_string(static_cast<int>(std::lround(v * 100.0f))) + "%";
        }
        inline std::string OnOff(bool on) {
            return on ? i18n::TrOr("options.on", "ON") : i18n::TrOr("options.off", "OFF");
        }
        inline float Snap(float f, float steps) {
            return std::round(std::clamp(f, 0.0f, 1.0f) * steps) / steps;
        }
        inline constexpr int kGuiScales[] = {0, 1, 2, 3, 4};
    }

    struct OptRow {
        OptRow(std::string label, std::string value, float fraction, std::function<void(float, bool)> apply,
               bool header = false, bool locked = false, bool wide = false, int tab = 0,
               std::string icon = {}, bool formatted = false)
            : label(std::move(label)), value(std::move(value)), fraction(fraction), apply(std::move(apply)),
              header(header), locked(locked), wide(wide), tab(tab), icon(std::move(icon)),
              formatted(formatted) {}

        std::string label, value;
        float fraction;
        std::function<void(float, bool)> apply;
        bool header;
        bool locked;
        bool wide;
        int tab;
        std::string icon;
        bool formatted;
        bool numericInput = true;
        settings::Page category = settings::Page::Video;
        // The description appears only on request. The note is always on the page: a state or an error.
        std::string section, description, note, keywords;
        bool alert = false, restart = false;
        std::vector<std::string> titleLines, noteLines;
        bool action = false, reset = false;
        bool toggle = false, choice = false;
        int stops = 0;
        std::vector<std::string> items;
        std::function<void(int)> select;
        std::function<void()> resetKey, clearKey, configure;
        bool stackCaption = false;
        int packIndex = -1;
        bool selection = false, selected = false;

        // The query is folded. Descriptions count, although the list does not show them.
        bool Matches(const std::string& query) const {
            if (query.empty())
                return true;
            const auto& page = settings::categories[static_cast<size_t>(category)];
            const auto* group = &page;
            while (!*group->group)
                --group;
            return settings::Matches(query, std::string(group->group) + " " + page.name + " " + section +
                                                " " + label + " " + keywords + " " + description + " " +
                                                note);
        }
        std::string Key() const {
            return std::to_string(int(category)) + "|" + section + "|" + label + "|" + keywords;
        }
    };

    struct OptionsModel {
        std::vector<OptRow> rows;
        int columns = 2;
        std::string title = i18n::TrOr("options.title", "Options");
        std::function<void(int)> navigate;

        // Group tags are independent of localized text and invisible to the classic layout.
        bool panel = false;
        void Group(settings::Page page, const char* name) {
            if (panel) {
                Header(name);
                rows.back().category = page;
                rows.back().section = name;
            }
        }
        void Header(const std::string& label) {
            OptRow row{label, "", -1.0f, [](float, bool) {}};
            row.header = true;
            rows.push_back(std::move(row));
        }
        void Nav(const std::string& label, int page) {
            rows.push_back({label, "", -1.0f, [go = navigate, page](float, bool click) {
                                if (click)
                                    go(page);
                            }});
            rows.back().action = true;
        }
        void Toggle(const std::string& label, bool& ref) {
            rows.push_back({label, options_detail::OnOff(ref), -1.0f, [&ref](float, bool click) {
                                if (click)
                                    ref = !ref;
                            }});
            rows.back().toggle = true;
        }
        void Slider(const std::string& label, const std::string& value, float fraction,
                    std::function<void(float)> set) {
            rows.push_back({label, value, fraction, [set = std::move(set)](float f, bool) {
                                set(f);
                            }});
        }
        void Choice(const std::string& label, std::string& ref,
                    std::vector<std::pair<std::string, std::string>> values) {
            std::string shown = ref;
            for (const auto& [id, name] : values)
                if (id == ref)
                    shown = name;
            rows.push_back({label, shown, -1.0f, [&ref, values](float, bool click) {
                                if (!click)
                                    return;
                                size_t at = 0;
                                for (size_t i = 0; i < values.size(); i++)
                                    if (values[i].first == ref)
                                        at = i;
                                ref = values[(at + 1) % values.size()].first;
                            }});
            rows.back().choice = true;
            if (panel) {
                for (const auto& item : values)
                    rows.back().items.push_back(item.second);
                rows.back().select = [&ref, values = std::move(values)](int i) {
                    ref = values.at(i).first;
                };
            }
        }
        void Volume(const char* key, const char* fallback, float& ref) {
            Slider(i18n::TrOr(key, fallback),
                   ref <= 0.001f ? i18n::TrOr("options.off", "OFF") : options_detail::Percent(ref), ref,
                   [&ref](float f) {
                       ref = options_detail::Snap(f, 100.0f);
                   });
        }
    };

}
