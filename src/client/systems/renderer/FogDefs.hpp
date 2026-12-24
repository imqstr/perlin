#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

namespace perlin {
    struct FogMedium {
        std::optional<float> start, end;
        std::optional<glm::vec3> color;
        bool relative = false;
    };

    enum class FogType { Air, Water, Lava, LavaResistance, Weather, PowderSnow };

    struct FogSettings {
        FogMedium air, water, lava, lavaResistance, weather, powderSnow;
    };

    class FogDefs {
    public:
        void Configure(const std::vector<std::string>& packDirs);
        bool Has(const std::string& identifier) const {
            return defs.find(identifier) != defs.end();
        }
        FogMedium Resolve(const std::vector<std::string>& stack, FogType medium, FogMedium base = {}) const;

    private:
        struct Folder {
            std::string pack;
            std::filesystem::file_time_type written;
            size_t files = 0;
            bool settled = false;
        };
        struct File {
            std::filesystem::file_time_type written;
            std::uintmax_t size = 0;
            std::optional<std::pair<std::string, FogSettings>> fog;
        };
        Folder Count(const std::string& pack) const;

        std::vector<Folder> folders;
        std::unordered_map<std::filesystem::path::string_type, File> files;
        std::unordered_map<std::string, FogSettings> defs;
    };
}
