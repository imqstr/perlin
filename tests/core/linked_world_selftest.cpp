#include "client/systems/storage/LinkedWorld.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace perlin::storage;

namespace {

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

TEST(LinkedWorld, LinksAWorldFolder) {
    const fs::path root = fs::temp_directory_path() /
                          ("perlin-linked-world-" +
                           std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);

    EXPECT_FALSE(WorldFolderError({}).empty());
    EXPECT_THAT(WorldFolderError(root / "missing"), testing::HasSubstr("does not exist"));
    Put(root / "file", "x");
    EXPECT_THAT(WorldFolderError(root / "file"), testing::HasSubstr("not a folder"));
    Put(root / "no-db" / "level.dat", "level");
    EXPECT_THAT(WorldFolderError(root / "no-db"), testing::HasSubstr("not a Bedrock world"));
    Put(root / "no-level" / "db" / "CURRENT", "x");
    EXPECT_THAT(WorldFolderError(root / "no-level"), testing::HasSubstr("not a Bedrock world"));
    const fs::path legacy = MakeWorld(root / "legacy");
    Put(legacy / ".perlin-software", "BDS\r\n");
    EXPECT_FALSE(WorldFolderError(legacy).empty());
    const fs::path world = MakeWorld(root / "My World");
    const fs::path other = MakeWorld(root / "Other");
    EXPECT_TRUE(WorldFolderError(world).empty());

    if (!SymlinksAllowed(root)) {

        fs::remove_all(root);
    }

    const fs::path links = root / "linked-worlds";
    const LinkedWorld first = LinkWorldFolder(world, links);
    EXPECT_TRUE(first.error.empty());
    EXPECT_EQ(first.name, "My World");
    const fs::path linkPath = fs::path(first.root) / "worlds" / first.folder;
    EXPECT_TRUE(fs::is_symlink(linkPath));
    EXPECT_TRUE(fs::equivalent(linkPath, world));
    // The server writes the world through the link; the files land in the world itself.
    Put(linkPath / "db" / "000003.log", "chunk");
    EXPECT_TRUE(fs::exists(world / "db" / "000003.log"));

    const LinkedWorld again = LinkWorldFolder(root / "." / "My World", links);
    EXPECT_TRUE(again.error.empty());
    EXPECT_EQ(again.root, first.root);
    EXPECT_EQ(again.folder, first.folder);

    const LinkedWorld second = LinkWorldFolder(other, links);
    EXPECT_TRUE(second.error.empty());
    EXPECT_NE(second.root, first.root);
    EXPECT_TRUE(fs::equivalent(fs::path(second.root) / "worlds" / second.folder, other));

    // A stale link from an older run is pointed at the world again.
    fs::remove(linkPath);
    fs::create_directory_symlink(other, linkPath);
    const LinkedWorld repaired = LinkWorldFolder(world, links);
    EXPECT_TRUE(repaired.error.empty());
    EXPECT_TRUE(fs::equivalent(linkPath, world));
    EXPECT_TRUE(fs::exists(other / "level.dat"));

    // A real folder where the link goes is never removed.
    fs::remove(linkPath);
    Put(linkPath / "keep.txt", "mine");
    const LinkedWorld blocked = LinkWorldFolder(world, links);
    EXPECT_FALSE(blocked.error.empty());
    EXPECT_TRUE(blocked.root.empty());
    EXPECT_TRUE(fs::exists(linkPath / "keep.txt"));

    EXPECT_FALSE(LinkWorldFolder(root / "missing", links).error.empty());

    fs::remove_all(root);
}
