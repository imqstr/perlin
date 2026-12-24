#include "client/screen/screens/pause/options/PausePackOptions.hpp"
#include "client/screen/PauseNavigation.hpp"
#include "client/screen/screens/ScreenInternal.hpp"
#include "client/screen/screens/pause/PauseFrame.hpp"
#include "client/systems/text/FormatCodes.hpp"
#include "client/systems/text/WrapFormattedText.hpp"
#include "util/Paths.hpp"
#include "util/SystemInfo.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace perlin::screen {
    using namespace options_detail;

    namespace {
        using Kind = PackSetting::Kind;
        using Names = std::vector<std::string>;
        constexpr int kRowWidth = 310, kLongestName = 200;

        std::string SliderText(float value) {
            char text[32];
            std::snprintf(text, sizeof(text), "%.6g", static_cast<double>(value));
            return text;
        }

        // The slider counts from its lowest value.
        float SliderValue(const PackSetting& setting, float fraction) {
            float value = setting.min + std::clamp(fraction, 0.0f, 1.0f) * (setting.max - setting.min);
            if (setting.step > 0)
                value = setting.min + std::round((value - setting.min) / setting.step) * setting.step;
            return std::clamp(value, setting.min, setting.max);
        }
    }

    void PauseScreen::OpenPackSettings(const std::string& name) {
        packUi.adjusted = name;
        packUi.reopenAdjusted = false;
        optionsUi.page = options_page::kPackSettings;
        optionsUi.sub = 0;
        optionsUi.scroll = 0.0f;
        optionsUi.signature.clear();
    }

    void PauseScreen::ClosePackSettings() {
        services.packChoices->Save();
        services.packSettingsChanged(packUi.reopenAdjusted);
        packUi.reopenAdjusted = false;
        optionsUi.page = panelSaved ? options_page::kMain : options_page::kResourcePacks;
    }

    void PauseScreen::BuildPackSettingsOptions(OptionsModel& m, PauseFrame&) {
        AddPackSettings(m, PackMetaFor(paths::DataDir() + "/texturepacks", packUi.adjusted),
                        *services.packChoices, PackMenuFont(), sysinfo::TotalMemory(), [this](bool reopen) {
                            packUi.reopenAdjusted |= reopen;
                            services.packSettingsChanged(false);
                        });
    }

    void AddPackSettings(OptionsModel& m, const PackMeta& meta, PackChoices& choices, const ui::McFont& font,
                         uint64_t memoryBytes, const std::function<void(bool)>& changed) {
        const PackOptions& pack = meta.options;
        m.title = ui::StripFormatCodes(meta.name) + " - " + i18n::TrOr("perlin.mods.settings", "Settings");
        m.columns = 1;

        const auto text = [&](const std::string& words) {
            for (const std::string& line : ui::WrapFormattedText(font, words, kRowWidth - 10)) {
                m.Header(line);
                m.rows.back().formatted = true;
            }
        };
        // Long names stand above the control, which then only shows its value.
        const auto named = [&](const std::string& words, const char* instead) {
            if (!words.contains('\n') && font.Width(words) <= kLongestName)
                return words;
            text(words);
            return std::string(instead);
        };
        const auto row = [&](std::string label, std::string value, float fraction,
                             std::function<void(float, bool)> apply) {
            if (label.empty())
                std::swap(label, value);
            m.rows.push_back({std::move(label), std::move(value), fraction, std::move(apply)});
            m.rows.back().formatted = true;
            m.rows.back().numericInput = false;
        };

        if (const int last = static_cast<int>(pack.subpacks.size()) - 1; last > 0) {
            const int chosen = choices.ChosenSubpack(pack, memoryBytes);
            row(i18n::TrOr("perlin.packs.variant", "Variant"),
                pack.subpacks[static_cast<size_t>(chosen)].name,
                static_cast<float>(chosen) / static_cast<float>(last),
                [changed, &choices, pack, chosen, last](float fraction, bool) {
                    const int wanted = static_cast<int>(
                        std::lround(std::clamp(fraction, 0.0f, 1.0f) * static_cast<float>(last)));
                    if (wanted == chosen)
                        return;
                    choices.ChooseSubpack(pack, wanted);
                    changed(true);
                });
        }
        for (const PackSetting& setting : pack.settings) {
            const PackSettingValue value = choices.Value(pack, setting);
            const auto set = [changed, &choices, pack, setting](PackSettingValue wanted) {
                choices.Set(pack, setting, std::move(wanted));
                changed(false);
            };
            switch (setting.kind) {
            case Kind::Label:
                text(setting.text);
                break;
            case Kind::Slider: {
                const float number = std::get<float>(value);
                row(named(setting.text, "Value"), SliderText(number),
                    (number - setting.min) / (setting.max - setting.min),
                    [set, setting](float fraction, bool) {
                        set(SliderValue(setting, fraction));
                    });
                break;
            }
            case Kind::Toggle: {
                const bool on = std::get<bool>(value);
                row(named(setting.text, ""), OnOff(on), -1.0f, [set, on](float, bool click) {
                    if (click)
                        set(!on);
                });
                break;
            }
            case Kind::Dropdown: {
                const std::string& chosen = std::get<Names>(value).front();
                const auto at = std::ranges::find(setting.options, chosen, &PackSetting::Option::name);
                const size_t next = static_cast<size_t>(at - setting.options.begin() + 1);
                row(named(setting.text, ""), at->text, -1.0f,
                    [set, name = setting.options[next % setting.options.size()].name](float, bool click) {
                        if (click)
                            set(Names{name});
                    });
                break;
            }
            case Kind::Multiselect: {
                text(setting.text);
                const Names& chosen = std::get<Names>(value);
                for (const PackSetting::Option& option : setting.options) {
                    const bool on = std::ranges::contains(chosen, option.name);
                    row(named(option.text, ""), OnOff(on), -1.0f,
                        [set, chosen, on, name = option.name](float, bool click) {
                            if (!click)
                                return;
                            Names wanted = chosen;
                            if (on)
                                std::erase(wanted, name);
                            else
                                wanted.push_back(name);
                            set(std::move(wanted));
                        });
                }
                break;
            }
            }
        }
        row(i18n::TrOr("perlin.packs.reset", "Reset to Defaults"), "", -1.0f,
            [changed, &choices, pack, memoryBytes](float, bool click) {
                if (!click)
                    return;
                const int before = choices.ChosenSubpack(pack, memoryBytes);
                choices.Reset(pack);
                changed(before != choices.ChosenSubpack(pack, memoryBytes));
            });
    }
}
