#pragma once
#include "client/systems/resources/SkinLoader.hpp"

#include <string>
#include <string_view>

namespace perlin::brand {
    inline constexpr std::string_view kSkinIdTag = "Perlin_";

    inline bool IsPerlinSkinId(std::string_view id) {
        return id.starts_with(kSkinIdTag);
    }

    // The name that a server and its players see: the pack of the skins a player adds, the file and the cape.
    inline std::string SentSkinId(const LoadedSkin& skin) {
        std::string id = skin.perlinBadge ? std::string(kSkinIdTag) : std::string();
        id += "aaaaaaaa-7b21-4637-9b63-8ad63622ef01.";
        id += !skin.skinId.empty() ? skin.skinId : skin.slimArms ? "CustomSlim" : "Custom";
        return id + skin.capeId;
    }
}
