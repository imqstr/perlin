#pragma once
#include <array>
#include <filesystem>
#include <string>

namespace perlin::clientassets {
    // Texture names only. Images are read from the runtime Java client archive.
    struct DefaultSkin {
        const char* name;
        const char* file;
        bool slim;
    };
    inline constexpr std::array<DefaultSkin, 7> defaultSkins = {{{"Ari", "ari.png", true},
                                                                 {"Efe", "efe.png", true},
                                                                 {"Kai", "kai.png", true},
                                                                 {"Makena", "makena.png", false},
                                                                 {"Noor", "noor.png", false},
                                                                 {"Sunny", "sunny.png", false},
                                                                 {"Zuri", "zuri.png", false}}};
    std::string Directory(const std::string& dataDir);
    bool Ready(const std::string& dataDir);
    bool BuildFromJar(const std::filesystem::path& jar, const std::string& dataDir);
}
