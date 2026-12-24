#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace perlin {
    class TexturePack;

    // Puts the entities, models, animations, particles and fogs of the player's own Bedrock packs into
    // folders, like those of a server. Returns the folders, the lowest pack first.
    std::vector<std::string> UnpackDefinitions(const TexturePack& packs,
                                               const std::filesystem::path& directory);
}
