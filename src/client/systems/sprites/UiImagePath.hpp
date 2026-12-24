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
        if (path.empty() || path.contains(':') ||
            (path.front() == '/' && std::filesystem::path(path).is_absolute()))
            return {};
        for (size_t at = 0; at != std::string::npos;) {
            const size_t end = path.find('/', at);
            if (std::string_view(path).substr(at, end - at) == "..")
                return {};
            at = end == std::string::npos ? end : end + 1;
        }
        const size_t nameAt = path.rfind('/') + 1;
        size_t folderEnd = nameAt;
        while (folderEnd > 1 && path[folderEnd - 1] == '/')
            folderEnd--;
        std::string name = path.substr(nameAt);
        for (auto& c : name)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const size_t dot = name.rfind('.');
        const std::string_view ext =
            dot == std::string::npos || dot == 0 ? std::string_view() : std::string_view(name).substr(dot);
        const bool explicitExt = ext == ".png" || ext == ".tga" || ext == ".jpg" || ext == ".jpeg";
        std::string lowered = path.substr(0, folderEnd);
        if (nameAt > 0 && lowered.back() != '/')
            lowered += '/';
        lowered += name;
        const bool sameName = lowered == path;
        std::vector<std::string> candidates;
        if (explicitExt) {
            candidates.push_back(std::move(path));
            if (!sameName)
                candidates.push_back(std::move(lowered));
            return candidates;
        }
        candidates.reserve(sameName ? 4 : 8);
        for (const char* suffix : {".png", ".tga", ".jpg", ".jpeg"}) {
            candidates.push_back(path + suffix);
            if (!sameName)
                candidates.push_back(lowered + suffix);
        }
        return candidates;
    }
}
