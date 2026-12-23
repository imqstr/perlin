#pragma once

#include <cstddef>
#include <functional>
#include <string_view>
#include <string>

namespace perlin::server::vanillapack {

    // Offline reference tooling only. The production server does not load or download these packs.
    enum class Refresh { CheckLatest, UseCached };

    // Retired compatibility API; always returns an empty path.
    std::string Ensure(const std::string& dataDir, bool download, Refresh refresh = Refresh::CheckLatest);

    // Whether a pack folder has structure templates and loot tables.
    bool HasStructures(const std::string& dir);

    // Builds the merged pack in `target` from a Bedrock Dedicated Server zip on disk. `kept` is
    // the number of files written.
    bool ExtractPack(const std::string& zipPath, const std::string& target, size_t& kept, std::string& error);

    // The entries of a .brarchive (the game's packed folder): calls `each` with every file's name
    // and contents. False when the bytes are not an archive.
    bool ReadArchive(const std::string& bytes,
                     const std::function<void(const std::string& name, std::string_view data)>& each);
}
