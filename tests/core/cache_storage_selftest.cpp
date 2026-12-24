#include "client/systems/storage/CacheStorage.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <cstdlib>
#include <fstream>
namespace fs = std::filesystem;
using namespace perlin::storage;

namespace {
    void Put(const fs::path& p, size_t n) {
        fs::create_directories(p.parent_path());
        std::ofstream f(p, std::ios::binary);
        f << std::string(n, 'x');
        EXPECT_TRUE(bool(f)) << "fixture write";
    }
}
TEST(CacheStorage, CleansOnlyItsOwnFiles) {
    const auto root = fs::temp_directory_path() /
                      ("perlin-storage-test-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Put(root / "server_packs/a.zip", 1024);
    Put(root / "server_packs/b.zip", 10);
    Put(root / "server_packs_extracted/a/file.json", 321);
    Put(root / "cache/chunk_blobs.bin", 64);
    Put(root / "featured/list.json", 20);
    Put(root / "singleplayer/worlds/world/level.dat", 512);
    Put(root / "mods/custom.wasm", 128);
    Put(root / "texturepacks/pack.zip", 128);
    Put(root / "accounts.json", 128);
    auto inv = Scan(root);
    EXPECT_EQ(inv.entries.size(), 5) << "inventory only known caches";
    EXPECT_FALSE(inv.incomplete);
    uint64_t bytes = 0;
    for (const auto& e : inv.entries)
        bytes += e.bytes;
    EXPECT_EQ(bytes, 1439) << "recursive sizes";
    EXPECT_EQ(Size(1024), "1.0 KiB") << "human sizes";
    EXPECT_EQ(Size(0), "0 B");
    for (auto key :
         {"../accounts.json", "cache/../accounts.json", "cache/..", "cache/", "cache/x/y", "cache/x\\y",
          "cache/C:bad", "mods/custom.wasm", "cache/.. ", "cache/a\nb", "cache/foo.", "server_packs"})
        EXPECT_FALSE(ValidKey(key)) << key;
    EXPECT_FALSE(WritePending(root, {"mods/custom.wasm"})) << "reject unsafe journal";
    EXPECT_TRUE(
        WritePending(root, {"server_packs/a.zip", "server_packs_extracted/a", "cache/chunk_blobs.bin"}))
        << "schedule selected";
    EXPECT_TRUE(fs::exists(root / "server_packs/a.zip")) << "no deletion before restart";
    EXPECT_EQ(ReadPending(root).size(), 3) << "persist pending";
    EXPECT_TRUE(
        WritePending(root, {"server_packs/a.zip", "server_packs_extracted/a", "cache/chunk_blobs.bin"}))
        << "replace journal";
    auto applied = ApplyPending(root);
    EXPECT_EQ(applied.removed, 3) << "startup cleanup";
    EXPECT_EQ(applied.failed, 0);
    EXPECT_TRUE(applied.journalSaved);
    EXPECT_FALSE(fs::exists(root / "server_packs/a.zip")) << "individual choice preserved";
    EXPECT_TRUE(fs::exists(root / "server_packs/b.zip"));
    EXPECT_TRUE(fs::exists(root / "singleplayer/worlds/world/level.dat")) << "protected data preserved";
    EXPECT_TRUE(fs::exists(root / "accounts.json"));
    EXPECT_TRUE(fs::exists(root / "mods/custom.wasm"));
    EXPECT_TRUE(fs::exists(root / "texturepacks/pack.zip"));
    EXPECT_TRUE(ReadPending(root).empty()) << "journal consumed";
    EXPECT_TRUE(WritePending(root, {"featured/list.json"}));
    EXPECT_TRUE(WritePending(root, {}));
    EXPECT_EQ(ApplyPending(root).removed, 0) << "cancel retains data";
    EXPECT_TRUE(fs::exists(root / "featured/list.json"));
    std::error_code ec;
    fs::create_directory_symlink(root / "singleplayer/worlds", root / "cache/escape", ec);
    if (!ec) {
        EXPECT_TRUE(Scan(root).incomplete) << "symlink excluded";
        EXPECT_TRUE(WritePending(root, {"cache/escape"})) << "schedule link key";
        auto r = ApplyPending(root);
        EXPECT_EQ(r.removed, 0) << "refuse link";
        EXPECT_EQ(r.failed, 1);
        EXPECT_TRUE(fs::exists(root / "singleplayer/worlds/world/level.dat")) << "link target intact";
        EXPECT_TRUE(WritePending(root, {})) << "cancel failed link";
        fs::remove(root / "cache/escape");
    }
    fs::remove_all(root);
}
