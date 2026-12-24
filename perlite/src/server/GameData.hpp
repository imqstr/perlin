#pragma once
#include <string>

namespace perlin::server {
    // Blocks, items, mobs, shapes and recipes are the same in every world. They are loaded once.
    bool LoadGameData(const std::string& blockDataDir, std::string& error);
    // Takes out what the mods of the last world put in.
    void ResetGameContent();
}
