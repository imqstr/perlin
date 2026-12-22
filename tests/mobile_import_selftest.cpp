#include "client/platform/sdl/MobileImport.hpp"
#include "util/FileIo.hpp"
#include "util/Paths.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>

int main() {
    namespace fs = std::filesystem;
    using perlin::platform::StageMobileImport;
    const auto root = fs::temp_directory_path() /
                      ("perlin-mobile-import-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root))
        return 1;
    int failures = 0;
    const auto check = [&](bool ok, const char* message) {
        if (!ok) {
            std::fprintf(stderr, "%s\n", message);
            ++failures;
        }
    };
    const auto source = (root / "opaque").string();
    for (size_t size : {65535, 65536, 65537, 131072}) {
        std::string pack(size, 'z');
        pack.replace(0, 4, "PK\003\004");
        check(perlin::file::Write(source, pack), "fixture write");
        const auto imported = StageMobileImport(root, source.c_str(), "pack", {});
        check(imported.extension() == ".zip" && perlin::file::Read(imported) == pack,
              "streamed pack differs");
    }
    check(StageMobileImport(root, source.c_str(), "pack", ".MCPACK").extension() == ".mcpack",
          "provider pack name");
    check(StageMobileImport(root, source.c_str(), "replay_media", ".MOV").extension() == ".mov",
          "provider video name");
    check(StageMobileImport(root, source.c_str(), "replay_media", "../a").empty(), "invalid media extension");
    check(StageMobileImport(source, source.c_str(), "pack", ".zip").empty(), "failed destination accepted");
    for (const char* invalid : {".", ".a_b", ".12345678"})
        check(StageMobileImport(root, source.c_str(), "replay_media", invalid).empty(),
              "invalid replay suffix accepted as pack");
    check(StageMobileImport(root, source.c_str(), "replay_media", ".123456A").extension() == ".123456a",
          "longest valid replay suffix");

    const auto checkSignature = [&](std::string_view bytes, const char* kind, const char* supplied,
                                    const char* prefix, const char* expected) {
        check(perlin::file::Write(source, bytes), "signature fixture write");
        const auto staged = StageMobileImport(root, source.c_str(), kind, supplied);
        if (!*expected) {
            check(staged.empty(), "unknown or incomplete signature accepted");
            return;
        }
        check(staged.filename().string().starts_with(prefix) && staged.extension() == expected &&
                  perlin::file::Read(staged) == bytes,
              "signature, filename or contents changed");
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
    check(perlin::file::Write(source, ""), "empty fixture write");
    check(StageMobileImport(root, source.c_str(), "pack", ".zip").empty(), "empty import accepted");
    const auto skin = root / "skins/test.png";
    check(perlin::file::Write(skin, "skin"), "skin fixture write");
    const std::string old = "/var/mobile/Containers/Data/Application/previous/Documents/";
    for (const std::string prefix : {"", "/private"})
        check(perlin::paths::RelocateIosDataPath(prefix + old + "skins/test.png", root.string()) ==
                  skin.generic_string(),
              "iOS container relocation");
    for (const auto& path : {old + "skins/missing.png", old + "/skins/test.png", old + "skins", old,
                             old + "skins/../skins/test.png", std::string("/other/Documents/skins/test.png")})
        check(perlin::paths::RelocateIosDataPath(path, root.string()) == path, "unrelated path changed");
    fs::remove_all(root);
    return failures ? 1 : 0;
}
