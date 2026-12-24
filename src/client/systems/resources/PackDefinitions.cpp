#include "client/systems/resources/PackDefinitions.hpp"

#include "client/systems/resources/TexturePack.hpp"
#include "util/FileIo.hpp"
#include "util/Log.hpp"
#include "util/PackPath.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <functional>
#include <set>
#include <string_view>

namespace perlin {
    namespace fs = std::filesystem;

    namespace {
        bool IsDefinition(std::string_view path) {
            static constexpr std::array<std::string_view, 9> kFolders = {"entity/",
                                                                         "models/",
                                                                         "animations/",
                                                                         "animation_controllers/",
                                                                         "render_controllers/",
                                                                         "attachables/",
                                                                         "particles/",
                                                                         "materials/",
                                                                         "fogs/"};
            return (path.ends_with(".json") || path.ends_with(".material")) &&
                   std::ranges::any_of(kFolders, [&](std::string_view folder) {
                       return path.starts_with(folder);
                   });
        }

        // The same content always gets the same folder, so an unchanged pack stays loaded.
        std::string FolderName(const std::map<std::string, std::string>& files) {
            uint64_t hash = 0;
            for (const auto& [path, text] : files)
                for (const std::string* part : {&path, &text})
                    hash = hash * 1099511628211ULL ^ std::hash<std::string>{}(*part);
            std::array<char, 17> name{};
            std::snprintf(name.data(), name.size(), "%016llx", static_cast<unsigned long long>(hash));
            return name.data();
        }
    }

    std::vector<std::string> UnpackDefinitions(const TexturePack& packs, const fs::path& directory) {
        std::vector<std::string> folders;
        std::set<fs::path> kept;
        for (size_t layer = packs.LayerCount(); layer-- > 0;) {
            const auto files = packs.LayerTexts(layer, IsDefinition);
            if (files.empty())
                continue;
            const fs::path folder = directory / FolderName(files);
            const fs::path done = folder / ".unpacked";
            std::error_code ec;
            if (!fs::exists(done, ec)) {
                bool written = true;
                for (const auto& [path, text] : files)
                    written &= file::Write(folder / paths::PackPath(path), text);
                if (!written || !file::Write(done, {})) {
                    Log("textures", "could not unpack {} definitions", files.size());
                    continue;
                }
            }
            kept.insert(folder);
            folders.push_back(folder.string());
        }
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(directory, ec))
            if (!kept.contains(entry.path())) {
                std::error_code removed;
                fs::remove_all(entry.path(), removed);
            }
        return folders;
    }
}
