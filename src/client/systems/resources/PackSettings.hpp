#pragma once
#include "util/JsonValue.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace perlin {
    // A slider, a switch, or the chosen names of a list.
    using PackSettingValue = std::variant<float, bool, std::vector<std::string>>;

    // One line on the settings page of a Bedrock pack.
    struct PackSetting {
        enum class Kind { Label, Slider, Toggle, Dropdown, Multiselect };
        struct Option {
            std::string name, text;
        };
        Kind kind = Kind::Label;
        std::string name, text;
        float min = 0, max = 0, step = 0;
        std::vector<Option> options;
        PackSettingValue initial;
    };

    // A folder of the pack that lies on top of the others, one at a time.
    struct Subpack {
        std::string folder, name;
        float memoryTier = 0;
    };

    struct PackOptions {
        std::string id;
        std::vector<PackSetting> settings;
        std::vector<Subpack> subpacks;
        bool Adjustable() const;
    };

    // `fallbackId` names a pack without an id of its own.
    PackOptions ReadPackOptions(const json::Value& manifest, const std::string& fallbackId);

    // What the player chose on the settings pages, by pack.
    class PackChoices {
    public:
        void Load(const std::string& file);
        bool Save() const;
        PackSettingValue Value(const PackOptions& pack, const PackSetting& setting) const;
        void Set(const PackOptions& pack, const PackSetting& setting, PackSettingValue value);
        // The index in the list of the pack, -1 without any.
        int ChosenSubpack(const PackOptions& pack, uint64_t memoryBytes) const;
        void ChooseSubpack(const PackOptions& pack, int index);
        void Reset(const PackOptions& pack);

        struct Choice {
            std::string subpack;
            std::map<std::string, float> sliders;
            std::map<std::string, bool> toggles;
            std::map<std::string, std::vector<std::string>> lists;
        };

    private:
        std::string path;
        std::map<std::string, Choice> packs;
    };

    // The settings of every active pack, as Molang asks for them.
    class ActivePackSettings {
    public:
        void Add(const PackOptions& pack, const PackChoices& choices);
        double Number(const std::string& name) const;
        bool Enabled(const std::string& name) const;
        bool Selected(const std::string& name, const std::string& option) const;

    private:
        std::unordered_map<std::string, PackSettingValue> values;
    };
}
