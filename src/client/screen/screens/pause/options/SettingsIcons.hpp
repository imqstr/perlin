#pragma once
#include "SettingsPanel.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "util/Resources.hpp"

namespace perlin::screen::settings {
    // Full paths, so that tools/check_resources.py can tell which icons are used.
    inline constexpr std::string_view tiles[] = {
        "ui/settings/video_settings.png",
        "ui/settings/quality.png",
        "ui/settings/animations.png",
        "ui/settings/particles.png",
        "ui/settings/hud.png",
        "ui/settings/chat.png",
        "ui/settings/language.png",
        "ui/settings/keyboard_mouse.png",
        "ui/settings/controller.png",
        "ui/settings/touch.png",
        "ui/settings/audio.png",
        "ui/settings/appearance.png",
        "ui/settings/world.png",
        "ui/settings/resource_packs.png",
        "ui/settings/shader_packs.png",
        "ui/settings/storage.png",
        "ui/settings/perlin.png",
    };
    static_assert(std::size(tiles) == count);
    inline Texture Icon(int index) {
        Texture result;
        std::string png;
        if (resources::Read(std::string(tiles[index]), png))
            LoadTextureMemory(reinterpret_cast<const unsigned char*>(png.data()), png.size(), result);
        return result;
    }
}
