#pragma once
#include <filesystem>
#include <string>

namespace perlin::storage {
    // Why a folder cannot be opened as a Bedrock world, or empty when it can.
    std::string WorldFolderError(const std::filesystem::path& world);

    struct LinkedWorld {
        std::string root;   // the singleplayer server's data directory
        std::string folder; // the world's name under root/worlds
        std::string name;   // shown until the server reads LevelName from level.dat
        std::string error;
    };

    // Perlite opens a world only as <root>/worlds/<folder>. A world elsewhere on disk is reached through a
    // symbolic link in a root of its own under linksDir, one root per world path, so two processes started
    // with different worlds never share a link.
    LinkedWorld LinkWorldFolder(const std::filesystem::path& world, const std::filesystem::path& linksDir);
}
