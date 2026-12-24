#include "client/platform/sdl/MobileImport.hpp"
#include "util/FileIo.hpp"
#include "util/Paths.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>

TEST(MobileImport, StagesFilesByTheirContent) {
    namespace fs = std::filesystem;
    using perlin::platform::StageMobileImport;
    const auto root = fs::temp_directory_path() /
                      ("perlin-mobile-import-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    EXPECT_TRUE(fs::create_directory(root));

    const auto source = (root / "opaque").string();
    for (size_t size : {65535, 65536, 65537, 131072}) {
        std::string pack(size, 'z');
        pack.replace(0, 4, "PK\003\004");
        EXPECT_TRUE(perlin::file::Write(source, pack)) << "fixture write";
        const auto imported = StageMobileImport(root, source.c_str(), "pack", {});
        EXPECT_EQ(imported.extension(), ".zip") << "streamed pack differs";
        EXPECT_EQ(perlin::file::Read(imported), pack);
    }
    EXPECT_EQ(StageMobileImport(root, source.c_str(), "pack", ".MCPACK").extension(), ".mcpack")
        << "provider pack name";
    EXPECT_EQ(StageMobileImport(root, source.c_str(), "replay_media", ".MOV").extension(), ".mov")
        << "provider video name";
    EXPECT_TRUE(StageMobileImport(root, source.c_str(), "replay_media", "../a").empty())
        << "invalid media extension";
    EXPECT_TRUE(StageMobileImport(source, source.c_str(), "pack", ".zip").empty())
        << "failed destination accepted";
    for (const char* invalid : {".", ".a_b", ".12345678"})
        EXPECT_TRUE(StageMobileImport(root, source.c_str(), "replay_media", invalid).empty())
            << "invalid replay suffix accepted as pack";
    EXPECT_EQ(StageMobileImport(root, source.c_str(), "replay_media", ".123456A").extension(), ".123456a")
        << "longest valid replay suffix";

    const auto checkSignature = [&](std::string_view bytes, const char* kind, const char* supplied,
                                    const char* prefix, const char* expected) {
        EXPECT_TRUE(perlin::file::Write(source, bytes)) << "signature fixture write";
        const auto staged = StageMobileImport(root, source.c_str(), kind, supplied);
        if (!*expected) {
            EXPECT_TRUE(staged.empty()) << "unknown or incomplete signature accepted";
            return;
        }
        EXPECT_TRUE(staged.filename().string().starts_with(prefix))
            << "signature, filename or contents changed";
        EXPECT_EQ(staged.extension(), expected);
        EXPECT_EQ(perlin::file::Read(staged), bytes);
        if (!staged.empty())
            fs::remove(staged);
    };
    checkSignature("PKx", "pack", "", "", "");
    checkSignature("PKxx", "pack", ".unknown", "import_", ".zip");
    checkSignature("text", "skin", "", "", "");
    checkSignature(std::string_view("\0asm", 4), "mod", "", "import_", ".wasm");
    checkSignature("\x89PNG", "skin", "", "skin_", ".png");
    checkSignature("\x89PNG", "cape", ".PNG", "cape_", ".png");
    checkSignature("PKxx", "skin", ".PNG", "skin_", ".png");
    EXPECT_TRUE(perlin::file::Write(source, "")) << "empty fixture write";
    EXPECT_TRUE(StageMobileImport(root, source.c_str(), "pack", ".zip").empty()) << "empty import accepted";
}

TEST(MobileImport, RelocatesOldPaths) {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() /
                      ("perlin-mobile-import-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto skin = root / "skins/test.png";
    EXPECT_TRUE(perlin::file::Write(skin, "skin")) << "skin fixture write";
    const std::string old = "/var/mobile/Containers/Data/Application/previous/Documents/";
    for (const std::string prefix : {"", "/private"})
        EXPECT_EQ(perlin::paths::RelocateIosDataPath(prefix + old + "skins/test.png", root.string()),
                  skin.generic_string())
            << "iOS container relocation";
    for (const auto& path : {old + "skins/missing.png", old + "/skins/test.png", old + "skins", old,
                             old + "skins/../skins/test.png", std::string("/other/Documents/skins/test.png")})
        EXPECT_EQ(perlin::paths::RelocateIosDataPath(path, root.string()), path) << "unrelated path changed";
    fs::remove_all(root);
}
