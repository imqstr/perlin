#pragma once
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::ui {
    inline std::string SpawnEggTextureKey(std::string_view item) {
        constexpr std::string_view suffix = "_spawn_egg";
        if (!item.ends_with(suffix))
            return {};
        const auto mob = item.substr(0, item.size() - suffix.size());
        if (mob == "tropical_fish")
            return "spawn_egg_tropicalfish";
        if (mob == "zombie_pigman")
            return "spawn_egg_zombified_piglin";
        return "spawn_egg_" + std::string(mob);
    }

    // These flat item icons use the straight, unpowered block textures.
    inline const char* FlatBlockItemTexture(std::string_view name) {
        if (name == "ladder")
            return "textures/blocks/ladder";
        if (name == "rail")
            return "textures/blocks/rail_normal";
        if (name == "golden_rail" || name == "powered_rail")
            return "textures/blocks/rail_golden";
        if (name == "detector_rail")
            return "textures/blocks/rail_detector";
        if (name == "activator_rail")
            return "textures/blocks/rail_activator";
        if (name == "glass_pane")
            return "textures/blocks/glass";
        constexpr std::string_view kStainedPane = "_stained_glass_pane";
        if (name.ends_with(kStainedPane)) {
            const std::string_view color = name.substr(0, name.size() - kStainedPane.size());
            if (color == "white")
                return "textures/blocks/glass_white";
            if (color == "orange")
                return "textures/blocks/glass_orange";
            if (color == "magenta")
                return "textures/blocks/glass_magenta";
            if (color == "light_blue")
                return "textures/blocks/glass_light_blue";
            if (color == "yellow")
                return "textures/blocks/glass_yellow";
            if (color == "lime")
                return "textures/blocks/glass_lime";
            if (color == "pink")
                return "textures/blocks/glass_pink";
            if (color == "gray")
                return "textures/blocks/glass_gray";
            if (color == "light_gray")
                return "textures/blocks/glass_silver";
            if (color == "cyan")
                return "textures/blocks/glass_cyan";
            if (color == "purple")
                return "textures/blocks/glass_purple";
            if (color == "blue")
                return "textures/blocks/glass_blue";
            if (color == "brown")
                return "textures/blocks/glass_brown";
            if (color == "green")
                return "textures/blocks/glass_green";
            if (color == "red")
                return "textures/blocks/glass_red";
            if (color == "black")
                return "textures/blocks/glass_black";
        }
        return nullptr;
    }

    // Candidate order is per resource-pack layer, never across all layers.
    inline std::vector<std::string> UiImageCandidates(std::string path) {
        std::replace(path.begin(), path.end(), '\\', '/');
        const std::filesystem::path p(path);
        if (path.empty() || p.is_absolute() || path.find(':') != std::string::npos)
            return {};
        for (const auto& part : p)
            if (part == "..")
                return {};
        const auto lower = [](std::string value) {
            for (auto& c : value)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return value;
        };
        const auto ext = lower(p.extension().string());
        const bool explicitExt = ext == ".png" || ext == ".tga" || ext == ".jpg" || ext == ".jpeg";
        std::vector<std::string> candidates;
        const auto add = [&](const std::string& name) {
            if (std::find(candidates.begin(), candidates.end(), name) == candidates.end())
                candidates.push_back(name);
        };
        if (explicitExt) {
            add(path);
            add(p.parent_path().empty() ? lower(p.filename().string())
                                        : (p.parent_path() / lower(p.filename().string())).generic_string());
        } else {
            for (const char* suffix : {".png", ".tga", ".jpg", ".jpeg"}) {
                add(path + suffix);
                add((p.parent_path() / lower(p.filename().string())).generic_string() + suffix);
            }
        }
        return candidates;
    }
}
