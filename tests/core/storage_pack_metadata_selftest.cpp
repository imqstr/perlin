#include "client/systems/storage/CacheStorage.hpp"
#include "../support/TestData.hpp"
#include "../support/TempDirectory.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <fstream>
namespace fs = std::filesystem;
using namespace perlin;

namespace {
    void Put(const fs::path& p, const std::string& s) {
        fs::create_directories(p.parent_path());
        std::ofstream f(p, std::ios::binary);
        f << s;
        EXPECT_TRUE(bool(f)) << "write fixture";
    }
}
TEST(StoragePackMetadata, ReadsPackNamesAndIcons) {
    const fs::path fixture = perlin::test::sourcePath("tests/core/data/storage");
    const auto root = fs::temp_directory_path() /
                      ("perlin-pack-metadata-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "server_packs");
    fs::copy_file(fixture / "fixture.mcpack", root / "server_packs/opaque.mcpack");
    const auto folder = root / "server_packs_extracted/opaque/wrapper";
    fs::create_directories(folder / "texts");
    fs::copy_file(fixture / "manifest.json", folder / "manifest.json");
    fs::copy_file(fixture / "pack_icon.png", folder / "pack_icon.png");
    Put(folder / "texts/en_US.lang", "pack.name=Extracted example\npack.description=Extracted description\n");
    Put(root / "server_packs_extracted/broken/manifest.json", "not JSON");
    Put(root / "cache/chunks.bin", "12345");
    Put(root / "texturepacks/protected/manifest.json", "personal pack");
    auto inv = storage::ScanWithPackMetadata(root, "es_ES");
    EXPECT_EQ(inv.entries.size(), 4) << "only allowed cache roots";
    for (const auto& e : inv.entries) {
        if (e.key == "server_packs/opaque.mcpack") {
            EXPECT_TRUE(e.pack.hasManifest) << "archive manifest and locale fallback";
            EXPECT_EQ(e.pack.name, "Paquete de ejemplo");
            EXPECT_EQ(e.pack.description, "Resource pack description");
            EXPECT_EQ(e.pack.version, "1.2.3") << "version and UUID";
            EXPECT_EQ(e.pack.uuid, "11111111-2222-4333-8444-555555555555");
            EXPECT_TRUE(e.pack.hasIcon) << "archive icon decoded and resized";
            EXPECT_EQ(e.pack.icon.width, 64);
            EXPECT_EQ(e.pack.icon.height, 64);
            EXPECT_EQ(e.pack.icon.pixels.size(), 64 * 64 * 4);
        } else if (e.key == "server_packs_extracted/opaque") {
            EXPECT_TRUE(e.pack.hasManifest) << "wrapped folder manifest and icon";
            EXPECT_EQ(e.pack.name, "Extracted example");
            EXPECT_TRUE(e.pack.hasIcon);
        } else if (e.key == "server_packs_extracted/broken") {
            EXPECT_FALSE(e.pack.hasManifest) << "invalid manifest falls back safely";
            EXPECT_FALSE(e.pack.hasIcon);
        } else
            EXPECT_FALSE(e.isPack) << "generated cache stays a cache entry";
    }
    EXPECT_TRUE(storage::WritePending(root, {"server_packs/opaque.mcpack"})) << "delete by physical path";
    EXPECT_EQ(storage::ApplyPending(root).removed, 1) << "metadata never changes deletion target";
    EXPECT_TRUE(fs::exists(folder));
    EXPECT_TRUE(fs::exists(root / "texturepacks/protected"));
    fs::remove_all(root);
}

TEST(StoragePackMetadata, ReadsWrappedJavaPackThumbnail) {
    const auto fixture = perlin::test::sourcePath("tests/core/data/storage/pack_icon.png");
    perlin::test::TempDirectory directory;
    const auto root = directory.Path() / "Example Pack";
    const auto wrapper = root / "export";
    Put(wrapper / "pack.mcmeta", R"({"pack":{"pack_format":1,"description":"Java pack"}})");
    fs::copy_file(fixture, wrapper / "pack.png");
    const auto meta = ReadPackMeta(root, "en_US");
    EXPECT_EQ(meta.description, "Java pack");
    ASSERT_TRUE(meta.hasIcon);
    EXPECT_EQ(meta.icon.width, 64);
    EXPECT_EQ(meta.icon.height, 64);
}
