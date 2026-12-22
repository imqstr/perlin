#include "client/ui/JsonUi.hpp"
#include "client/systems/text/FormatColors.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::ui {
    namespace {
        bool ReadFormatColor(const json::Value& value, uint32_t& rgb) {
            if (!value.IsArray() || value.ArrayOrEmpty().size() < 3)
                return false;
            float channels[3];
            bool byteScale = false;
            for (int i = 0; i < 3; ++i) {
                if (!value.ArrayOrEmpty()[i].IsNumber())
                    return false;
                channels[i] = static_cast<float>(value.ArrayOrEmpty()[i].NumberOr());
                // A single channel above one selects byte units for the entire triplet.
                byteScale = byteScale || channels[i] > 1.0f;
            }
            rgb = 0;
            for (float channel : channels) {
                const float intensity = byteScale ? channel : channel * 255.0f;
                rgb = (rgb << 8) | static_cast<uint32_t>(std::clamp(std::lround(intensity), 0L, 255L));
            }
            return true;
        }

        void ApplyFormatColors(const Vars& globals) {
            static const std::pair<const char*, char> kMaterials[] = {
                {"minecoin_gold", 'g'}, {"quartz", 'h'}, {"iron", 'i'},     {"netherite", 'j'},
                {"redstone", 'm'},      {"copper", 'n'}, {"gold", 'p'},     {"emerald", 'q'},
                {"diamond", 's'},       {"lapis", 't'},  {"amethyst", 'u'}, {"resin", 'v'}};
            std::vector<std::pair<char, uint32_t>> colors;
            uint32_t rgb = 0;
            for (char code : std::string_view("0123456789abcdefghijmnpqstuv")) {
                const auto it = globals.find(std::string("$") + code + "_color_format");
                if (it != globals.end() && ReadFormatColor(it->second, rgb))
                    colors.emplace_back(code, rgb);
            }
            // Later entries win when a pack supplies both a code and a material color.
            for (const auto& [name, code] : kMaterials) {
                const auto it = globals.find(std::string("$material_") + name + "_color");
                if (it != globals.end() && ReadFormatColor(it->second, rgb))
                    colors.emplace_back(code, rgb);
            }
            SetFormatColorOverrides(colors);
        }
    }

    UiLibrary::UiLibrary() {
        SetGlobalsObserver(ApplyFormatColors);
    }

    void UiLibrary::PreservePackHud(bool preserve) {
        SetDefinitionFilter([preserve](std::string_view ns, std::string_view file, std::string_view name) {
            return !preserve || ns != "hud" || file != "_perlin_java.json" || name != "hud_title_text";
        });
    }

    void UiLibrary::DeferFormatColors() {
        SetGlobalsObserver({});
    }

    void UiLibrary::PublishFormatColors() {
        ApplyFormatColors(GlobalVariables());
        SetGlobalsObserver(ApplyFormatColors);
    }
}
