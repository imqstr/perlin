#include "world/level/block/Harvest.hpp"

#include "util/Strings.hpp"

#include <array>
#include <cstdlib>
#include <mutex>
#include <string>
#include <unordered_map>

namespace perlin::blocks {
    namespace {
        std::unordered_map<std::string, Harvest> table;
        std::once_flag loaded;

        items::ToolKind ToolNamed(std::string_view name) {
            using items::ToolKind;
            constexpr std::array names{std::pair{std::string_view("pickaxe"), ToolKind::Pickaxe},
                                       std::pair{std::string_view("axe"), ToolKind::Axe},
                                       std::pair{std::string_view("shovel"), ToolKind::Shovel},
                                       std::pair{std::string_view("hoe"), ToolKind::Hoe},
                                       std::pair{std::string_view("shears"), ToolKind::Shears},
                                       std::pair{std::string_view("sword"), ToolKind::Sword}};
            for (const auto& [text, tool] : names) {
                if (text == name) {
                    return tool;
                }
            }
            return ToolKind::None;
        }

        std::string_view Cut(std::string_view& text, char separator) {
            const size_t at = text.find(separator);
            const std::string_view part = text.substr(0, at);
            text.remove_prefix(at == std::string_view::npos ? text.size() : at + 1);
            return part;
        }
    }

    void LoadHarvest(std::string_view text) {
        std::call_once(loaded, [&] {
            while (!text.empty()) {
                std::string_view line = Cut(text, '\n');
                if (line.empty() || line.starts_with('#')) {
                    continue;
                }
                const std::string name(Cut(line, '\t'));
                Harvest& row = table[name];
                row.hardness = std::strtof(std::string(Cut(line, '\t')).c_str(), nullptr);
                row.tool = ToolNamed(Cut(line, '\t'));
                row.level = std::atoi(std::string(line).c_str());
            }
        });
    }

    const Harvest* FindHarvest(std::string_view block) {
        const auto it = table.find(std::string(str::StripNamespace(block)));
        return it == table.end() ? nullptr : &it->second;
    }
}
