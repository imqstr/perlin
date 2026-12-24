#pragma once
#include "client/systems/resources/SkinLoader.hpp"

#include <string>
#include <string_view>

namespace perlin::brand {
    inline constexpr std::string_view kSkinIdTag = "Perlin_";

    inline bool IsPerlinSkinId(std::string_view id) {
        return id.starts_with(kSkinIdTag);
    }

    // The name that a server and its players see.
    inline std::string SentSkinId(const LoadedSkin& skin) {
        const std::string id = !skin.skinId.empty() ? skin.skinId
                               : skin.slimArms      ? "default_CustomSlim"
                                                    : "default_Custom";
        return skin.perlinBadge ? std::string(kSkinIdTag) + id : id;
    }
}
