#include "client/systems/storage/LinkedWorld.hpp"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace perlin::storage;

namespace {
    int failures = 0;
    void Check(bool ok, const char* what, int line) {
        if (!ok) {
            std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
            failures++;
        }
    }
#define CHECK(x) Check((x), #x, __LINE__)

    void Put(const fs::path& path, const std::string& text) {
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
    }

    fs::path MakeWorld(const fs::path& dir) {
        Put(dir / "level.dat", "level");
        Put(dir / "db" / "CURRENT", "MANIFEST-000001\n");
        return dir;
    }

    bool SymlinksAllowed(const fs::path& scratch) {
        std::error_code ec;
        fs::create_directories(scratch / "probe-target", ec);
        fs::create_directory_symlink(scratch / "probe-target", scratch / "probe-link", ec);
        return !ec;
    }
}

int main() {
    const fs::path root = fs::temp_directory_path() /
                          ("perlin-linked-world-" +
                           std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);

    CHECK(!WorldFolderError({}).empty());
    CHECK(WorldFolderError(root / "missing").find("does not exist") != std::string::npos);
    Put(root / "file", "x");
    CHECK(WorldFolderError(root / "file").find("not a folder") != std::string::npos);
    Put(root / "no-db" / "level.dat", "level");
    CHECK(WorldFolderError(root / "no-db").find("not a Bedrock world") != std::string::npos);
    Put(root / "no-level" / "db" / "CURRENT", "x");
    CHECK(WorldFolderError(root / "no-level").find("not a Bedrock world") != std::string::npos);
    const fs::path legacy = MakeWorld(root / "legacy");
    Put(legacy / ".perlin-software", "BDS\r\n");
    CHECK(!WorldFolderError(legacy).empty());
    const fs::path world = MakeWorld(root / "My World");
    const fs::path other = MakeWorld(root / "Other");
    CHECK(WorldFolderError(world).empty());

    if (!SymlinksAllowed(root)) {
        std::puts("linked_world_selftest passed (symbolic links unavailable here; link checks skipped)");
        fs::remove_all(root);
        return failures ? 1 : 0;
    }

    const fs::path links = root / "linked-worlds";
    const LinkedWorld first = LinkWorldFolder(world, links);
    CHECK(first.error.empty());
    CHECK(first.name == "My World");
    const fs::path linkPath = fs::path(first.root) / "worlds" / first.folder;
    CHECK(fs::is_symlink(linkPath));
    CHECK(fs::equivalent(linkPath, world));
    // The server writes the world through the link; the files land in the world itself.
    Put(linkPath / "db" / "000003.log", "chunk");
    CHECK(fs::exists(world / "db" / "000003.log"));

    const LinkedWorld again = LinkWorldFolder(root / "." / "My World", links);
    CHECK(again.error.empty() && again.root == first.root && again.folder == first.folder);

    const LinkedWorld second = LinkWorldFolder(other, links);
    CHECK(second.error.empty() && second.root != first.root);
    CHECK(fs::equivalent(fs::path(second.root) / "worlds" / second.folder, other));

    // A stale link from an older run is pointed at the world again.
    fs::remove(linkPath);
    fs::create_directory_symlink(other, linkPath);
    const LinkedWorld repaired = LinkWorldFolder(world, links);
    CHECK(repaired.error.empty() && fs::equivalent(linkPath, world));
    CHECK(fs::exists(other / "level.dat"));

    // A real folder where the link goes is never removed.
    fs::remove(linkPath);
    Put(linkPath / "keep.txt", "mine");
    const LinkedWorld blocked = LinkWorldFolder(world, links);
    CHECK(!blocked.error.empty() && blocked.root.empty());
    CHECK(fs::exists(linkPath / "keep.txt"));

    CHECK(!LinkWorldFolder(root / "missing", links).error.empty());

    fs::remove_all(root);
    if (failures) {
        std::fprintf(stderr, "linked_world_selftest FAILED (%d)\n", failures);
        return 1;
    }
    std::puts("linked_world_selftest passed");
    return 0;
}
