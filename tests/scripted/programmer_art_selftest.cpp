#include "../support/Arguments.hpp"
#include "client/systems/resources/ProgrammerArt.hpp"
#include "util/FileIo.hpp"

#include <gtest/gtest.h>

using namespace perlin;

TEST(ProgrammerArt, InstallsOnlyTheVerifiedArchive) {
    const auto& arguments = perlin::test::arguments();
    ASSERT_EQ(arguments.size(), 2) << "expects an archive and a data folder";
    std::string bytes;
    EXPECT_TRUE(file::Read(arguments[0], bytes)) << "fixture archive";
    const std::string dataDir = arguments[1];
    const std::string hash = file::Read(arguments[0] + ".sha1");
    json::Value root;
    std::string error;
    const auto index = "{\"objects\":{\"minecraft/resourcepacks/programmer_art.zip\":{\"hash\":\"" + hash +
                       "\",\"size\":" + std::to_string(bytes.size()) + "}}}";
    EXPECT_TRUE(json::Value::Parse(index, root, error)) << "asset index JSON";
    auto asset = programmerart::Find(root);
    ASSERT_TRUE(asset) << "official content address";
    EXPECT_EQ(asset->Url(), "https://resources.download.minecraft.net/" + hash.substr(0, 2) + "/" + hash);
    EXPECT_FALSE(programmerart::Available(dataDir)) << "fresh install";
    std::filesystem::create_directories(programmerart::Path(dataDir).parent_path());
    EXPECT_TRUE(file::Write(programmerart::Path(dataDir), std::string(40, 'x')))
        << "simulate corrupt cached file";
    EXPECT_FALSE(programmerart::Available(dataDir)) << "reject non-ZIP cache";
    auto corrupt = bytes;
    corrupt.back() ^= 1;
    EXPECT_FALSE(programmerart::Install(dataDir, *asset, corrupt)) << "reject checksum mismatch";
    EXPECT_FALSE(programmerart::Available(dataDir)) << "bad download not visible";
    EXPECT_TRUE(programmerart::Install(dataDir, *asset, bytes)) << "verified pack install";
    EXPECT_TRUE(programmerart::Available(dataDir)) << "cached original bytes";
    EXPECT_EQ(file::Read(programmerart::Path(dataDir)), bytes);
    EXPECT_TRUE(programmerart::Install(dataDir, *asset, bytes)) << "idempotent cached install";
    auto* entry = root.Find("objects")->Find("minecraft/resourcepacks/programmer_art.zip");
    entry->Set("hash", json::Value("../invalid"));
    EXPECT_FALSE(programmerart::Find(root)) << "reject malformed object hash";
    entry->Set("hash", json::Value(hash));
    entry->Set("size", json::Value(1e10));
    EXPECT_FALSE(programmerart::Find(root)) << "reject oversize object";
}
