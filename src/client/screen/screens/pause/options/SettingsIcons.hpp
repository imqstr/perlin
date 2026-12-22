#pragma once
#include "SettingsPanel.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "util/Resources.hpp"

namespace perlin::screen::settings {
    inline constexpr std::string_view tiles[] = {
        "video_settings", "quality",        "animations",   "particles", "hud",   "chat",
        "language",       "keyboard_mouse", "controller",   "touch",     "audio", "appearance",
        "world",          "resource_packs", "shader_packs", "storage",   "perlin"};
    static_assert(std::size(tiles) == count);
    inline Texture Icon(int index) {
        Texture result;
        std::string png;
        if (resources::Read("ui/settings/" + std::string(tiles[index]) + ".png", png))
            LoadTextureMemory(reinterpret_cast<const unsigned char*>(png.data()), png.size(), result);
        return result;
    }
}
