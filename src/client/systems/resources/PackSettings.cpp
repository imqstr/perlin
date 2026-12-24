#include "client/systems/resources/PackSettings.hpp"

#include "util/FileIo.hpp"
#include "util/Json.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>

namespace perlin {
    namespace {
        using Kind = PackSetting::Kind;
        using Names = std::vector<std::string>;

        std::string Text(const json::Value& object, const char* key) {
            const json::Value* found = object.Find(key);
            return found ? found->StringOr("") : std::string();
        }

        float Number(const json::Value& object, const char* key, float fallback) {
            const json::Value* found = object.Find(key);
            const float value = found ? static_cast<float>(found->NumberOr(fallback)) : fallback;
            return std::isfinite(value) ? value : fallback;
        }

        Names NamesIn(const json::Value* list) {
            Names names;
            if (list && list->IsString())
                names.push_back(list->StringOrEmpty());
            else if (list && list->IsArray())
                for (const json::Value& name : list->ArrayOrEmpty())
                    names.push_back(name.StringOr(""));
            return names;
        }

        bool Offered(const PackSetting& setting, const std::string& name) {
            return std::ranges::contains(setting.options, name, &PackSetting::Option::name);
        }

        // Only what the pack still offers. A dropdown always has one name.
        Names Offered(const PackSetting& setting, Names names) {
            std::erase_if(names, [&](const std::string& name) {
                return !Offered(setting, name);
            });
            if (setting.kind == Kind::Dropdown) {
                if (names.empty())
                    names.push_back(setting.options.front().name);
                names.resize(1);
            }
            return names;
        }

        std::optional<PackSetting> ReadSetting(const json::Value& entry) {
            const std::string type = Text(entry, "type");
            const json::Value* initial = entry.Find("default");
            PackSetting setting{.name = Text(entry, "name"), .text = Text(entry, "text")};
            if (type == "label")
                return setting;
            if (setting.name.empty())
                return std::nullopt;
            if (type == "toggle") {
                setting.kind = Kind::Toggle;
                setting.initial = initial && initial->BoolOr();
                return setting;
            }
            if (type == "slider") {
                setting.kind = Kind::Slider;
                setting.min = Number(entry, "min", 0);
                setting.max = Number(entry, "max", 0);
                setting.step = std::max(0.0f, Number(entry, "step", 0));
                if (setting.min >= setting.max)
                    return std::nullopt;
                setting.initial = std::clamp(Number(entry, "default", setting.min), setting.min, setting.max);
                return setting;
            }
            if (type != "dropdown" && type != "multiselect")
                return std::nullopt;
            setting.kind = type == "dropdown" ? Kind::Dropdown : Kind::Multiselect;
            if (const json::Value* options = entry.Find("options"); options && options->IsArray())
                for (const json::Value& option : options->ArrayOrEmpty()) {
                    PackSetting::Option& added = setting.options.emplace_back(
                        PackSetting::Option{Text(option, "name"), Text(option, "text")});
                    if (added.text.empty())
                        added.text = added.name;
                }
            std::erase_if(setting.options, [](const PackSetting::Option& option) {
                return option.name.empty();
            });
            if (setting.options.empty())
                return std::nullopt;
            setting.initial = Offered(setting, NamesIn(initial));
            return setting;
        }
    }

    bool PackOptions::Adjustable() const {
        return subpacks.size() > 1 || std::ranges::any_of(settings, [](const PackSetting& setting) {
                   return setting.kind != Kind::Label;
               });
    }

    PackOptions ReadPackOptions(const json::Value& manifest, const std::string& fallbackId) {
        PackOptions pack{.id = fallbackId};
        if (const json::Value* header = manifest.Find("header"))
            if (std::string id = Text(*header, "uuid"); !id.empty())
                pack.id = std::move(id);
        if (const json::Value* list = manifest.Find("settings"); list && list->IsArray())
            for (const json::Value& entry : list->ArrayOrEmpty())
                if (auto setting = ReadSetting(entry))
                    pack.settings.push_back(std::move(*setting));
        if (const json::Value* list = manifest.Find("subpacks"); list && list->IsArray())
            for (const json::Value& entry : list->ArrayOrEmpty()) {
                Subpack subpack{Text(entry, "folder_name"), Text(entry, "name"),
                                Number(entry, "memory_tier", 0)};
                const bool inside = !subpack.folder.empty() &&
                                    subpack.folder.find_first_of("/\\:") == std::string::npos &&
                                    subpack.folder != "." && subpack.folder != "..";
                if (inside)
                    pack.subpacks.push_back(std::move(subpack));
            }
        return pack;
    }

    void PackChoices::Load(const std::string& file) {
        path = file;
        packs.clear();
        if (std::string text; file::Read(path, text))
            if (auto stored = json::Read<std::map<std::string, Choice>>(text))
                packs = std::move(*stored);
    }

    bool PackChoices::Save() const {
        return !path.empty() && file::Write(path, json::Write(packs));
    }

    PackSettingValue PackChoices::Value(const PackOptions& pack, const PackSetting& setting) const {
        const auto choice = packs.find(pack.id);
        if (choice == packs.end())
            return setting.initial;
        const auto chosen = [&](const auto& values, const auto& read) -> PackSettingValue {
            const auto found = values.find(setting.name);
            return found == values.end() ? setting.initial : PackSettingValue(read(found->second));
        };
        switch (setting.kind) {
        case Kind::Label:
            break;
        case Kind::Slider:
            return chosen(choice->second.sliders, [&](float value) {
                return std::clamp(value, setting.min, setting.max);
            });
        case Kind::Toggle:
            return chosen(choice->second.toggles, std::identity{});
        case Kind::Dropdown:
        case Kind::Multiselect:
            return chosen(choice->second.lists, [&](const Names& names) {
                return Offered(setting, names);
            });
        }
        return setting.initial;
    }

    void PackChoices::Set(const PackOptions& pack, const PackSetting& setting, PackSettingValue value) {
        Choice& choice = packs[pack.id];
        if (const float* number = std::get_if<float>(&value))
            choice.sliders[setting.name] = *number;
        else if (const bool* on = std::get_if<bool>(&value))
            choice.toggles[setting.name] = *on;
        else
            choice.lists[setting.name] = std::move(std::get<Names>(value));
    }

    int PackChoices::ChosenSubpack(const PackOptions& pack, uint64_t memoryBytes) const {
        if (const auto choice = packs.find(pack.id); choice != packs.end())
            for (size_t i = 0; i < pack.subpacks.size(); ++i)
                if (pack.subpacks[i].folder == choice->second.subpack)
                    return static_cast<int>(i);
        // The best one that the device has the memory for. A tier is a quarter of a gibibyte.
        constexpr double kTierBytes = 256.0 * 1024.0 * 1024.0;
        for (size_t i = pack.subpacks.size(); i-- > 1;)
            if (pack.subpacks[i].memoryTier * kTierBytes <= static_cast<double>(memoryBytes))
                return static_cast<int>(i);
        return pack.subpacks.empty() ? -1 : 0;
    }

    void PackChoices::ChooseSubpack(const PackOptions& pack, int index) {
        packs[pack.id].subpack = pack.subpacks.at(static_cast<size_t>(index)).folder;
    }

    void PackChoices::Reset(const PackOptions& pack) {
        packs.erase(pack.id);
    }

    void ActivePackSettings::Add(const PackOptions& pack, const PackChoices& choices) {
        for (const PackSetting& setting : pack.settings)
            if (setting.kind != Kind::Label)
                values.try_emplace(setting.name, choices.Value(pack, setting));
    }

    double ActivePackSettings::Number(const std::string& name) const {
        const auto found = values.find(name);
        const float* number = found == values.end() ? nullptr : std::get_if<float>(&found->second);
        return number ? *number : 0.0;
    }

    bool ActivePackSettings::Enabled(const std::string& name) const {
        const auto found = values.find(name);
        const bool* on = found == values.end() ? nullptr : std::get_if<bool>(&found->second);
        return on && *on;
    }

    bool ActivePackSettings::Selected(const std::string& name, const std::string& option) const {
        const auto found = values.find(name);
        const Names* names = found == values.end() ? nullptr : std::get_if<Names>(&found->second);
        return names && std::ranges::contains(*names, option);
    }
}
