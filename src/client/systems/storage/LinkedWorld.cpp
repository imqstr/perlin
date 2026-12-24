#include "client/systems/storage/LinkedWorld.hpp"
#include "client/systems/storage/LegacyWorld.hpp"

#include <cstdint>
#include <cstdio>

namespace perlin::storage {
    namespace fs = std::filesystem;

    namespace {
        constexpr const char* kLinkFolder = "world";

        std::string PathHash(const std::string& text) {
            uint64_t hash = 14695981039346656037ull;
            for (const unsigned char c : text) {
                hash ^= c;
                hash *= 1099511628211ull;
            }
            char hex[17];
            std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(hash));
            return hex;
        }
    }

    std::string WorldFolderError(const fs::path& world) {
        if (world.empty())
            return "no world folder given";
        std::error_code ec;
        const std::string shown = world.string();
        if (!fs::exists(world, ec))
            return shown + " does not exist";
        if (!fs::is_directory(world, ec))
            return shown + " is not a folder";
        if (!fs::is_regular_file(world / "level.dat", ec) || !fs::is_directory(world / "db", ec))
            return shown + " is not a Bedrock world (it needs level.dat and a db folder)";
        if (screen::IsLegacyExternalWorld(world))
            return screen::kLegacyWorldMessage;
        return {};
    }

    LinkedWorld LinkWorldFolder(const fs::path& world, const fs::path& linksDir) {
        LinkedWorld out;
        std::error_code ec;
        const fs::path target = fs::canonical(world, ec);
        if (ec) {
            out.error = "cannot resolve " + world.string() + ": " + ec.message();
            return out;
        }
        const fs::path root = linksDir / PathHash(target.generic_string());
        const fs::path link = root / "worlds" / kLinkFolder;
        fs::create_directories(link.parent_path(), ec);
        if (ec) {
            out.error = "cannot create " + link.parent_path().string() + ": " + ec.message();
            return out;
        }
        const fs::file_status status = fs::symlink_status(link, ec);
        if (fs::is_symlink(status)) {
            // A link left by an earlier run is replaced unless it already points at this world.
            if (fs::read_symlink(link, ec) != target)
                fs::remove(link, ec);
        } else if (fs::exists(status)) {
            out.error = link.string() + " is in the way and is not a link";
            return out;
        }
        if (!fs::is_symlink(fs::symlink_status(link, ec))) {
            fs::create_directory_symlink(target, link, ec);
            if (ec) {
                out.error = "cannot link " + link.string() + " to the world: " + ec.message();
                return out;
            }
        }
        out.root = root.string();
        out.folder = kLinkFolder;
        out.name = target.filename().string();
        return out;
    }
}
