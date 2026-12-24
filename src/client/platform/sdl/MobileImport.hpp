#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace perlin::platform {
    inline std::string ImportPrefix(std::string_view kind) {
        if (kind == "cape")
            return "cape_";
        if (kind == "skin")
            return "skin_";
        return "import_";
    }

    std::filesystem::path StageMobileImport(const std::filesystem::path& directory, const char* source,
                                            std::string_view kind, std::string extension);
}
