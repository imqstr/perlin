#include "client/ui/JsonUi.hpp"
#include "client/systems/text/FormatColors.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::ui {
    namespace {
        namespace fs = std::filesystem;

        bool AnyUiFile(const std::vector<std::string>& roots, const auto& matches) {
            for (const auto& root : roots) {
                std::error_code ec;
                if (!fs::is_directory(root, ec))
                    continue;
                for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
                    if (!it->is_regular_file(ec) || it->path().extension() != ".json")
                        continue;
                    std::ifstream in(it->path(), std::ios::binary);
                    if (matches(std::string{std::istreambuf_iterator<char>(in),
                                            std::istreambuf_iterator<char>()}))
                        return true;
                }
            }
            return false;
        }

        bool HasMember(std::string_view text, std::string_view key, std::string_view value) {
            constexpr std::string_view kSpace = " \t\r\n";
            for (size_t at = text.find(key); at != std::string_view::npos; at = text.find(key, at + 1)) {
                at = text.find_first_not_of(kSpace, at + key.size());
                if (at == std::string_view::npos)
                    break;
                if (text[at] != ':')
                    continue;
                at = text.find_first_not_of(kSpace, at + 1);
                if (at == std::string_view::npos)
                    break;
                if (text.substr(at).starts_with(value))
                    return true;
            }
            return false;
        }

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

    bool DefinesTitleText(const std::vector<std::string>& roots) {
        return AnyUiFile(roots, [](const std::string& text) {
            static constexpr std::string_view kKey = "\"hud_title_text";
            for (size_t at = text.find(kKey); at != std::string::npos; at = text.find(kKey, at + 1)) {
                const size_t next = at + kKey.size();
                if (next >= text.size() || (text[next] != '"' && text[next] != '@'))
                    continue;
                size_t colon = text.find('"', next);
                if (colon == std::string::npos)
                    break;
                colon = text.find_first_not_of(" \t\r\n", colon + 1);
                if (colon != std::string::npos && text[colon] == ':')
                    return true;
            }
            return false;
        });
    }

    bool DrawsBesideTheHotbar(const std::vector<std::string>& roots) {
        return AnyUiFile(roots, [](const std::string& text) {
            return text.find("\"textures/ui/hotbar_") != std::string::npos ||
                   (HasMember(text, "\"namespace\"", "\"hud\"") &&
                    HasMember(text, "\"anchor_from\"", "\"bottom_middle\""));
        });
    }

    void UiLibrary::PreservePackHud(bool title, bool hotbar) {
        SetDefinitionFilter(
            [title, hotbar](std::string_view ns, std::string_view file, std::string_view name) {
                if (ns != "hud" || file != "_perlin_java.json")
                    return true;
                return !(title && name == "hud_title_text") &&
                       !(hotbar && name == "centered_gui_elements_at_bottom_middle");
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
