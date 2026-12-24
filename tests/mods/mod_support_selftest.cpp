#include "client/systems/mods/ModSupport.hpp"

#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <string>

using namespace perlin::mods::support;
namespace fs = std::filesystem;

namespace {

    void Leb(std::string& out, size_t v) {
        do {
            unsigned char byte = v & 0x7F;
            v >>= 7;
            out += static_cast<char>(byte | (v ? 0x80 : 0));
        } while (v);
    }

    std::string CustomSection(const std::string& name, const std::string& payload) {
        std::string body;
        Leb(body, name.size());
        body += name;
        body += payload;
        std::string section(1, '\0');
        Leb(section, body.size());
        return section + body;
    }

    const std::string kHeader("\0asm\x01\0\0\0", 8);

    std::string WriteTemp(const std::string& name, const std::string& bytes) {
        const fs::path path = fs::temp_directory_path() / ("perlin_mod_support_" + name);
        std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes;
        return path.string();
    }
}

TEST(ModSupport, RelativePathsCannotEscape) {
    fs::path out;
    EXPECT_TRUE(SafeRelative("a/b.png", out)) << "plain relative path";
    EXPECT_EQ(out, fs::path("a/b.png"));
    EXPECT_TRUE(SafeRelative("a/./b", out)) << "dot segments are normalised";
    EXPECT_EQ(out, fs::path("a/b"));
    EXPECT_FALSE(SafeRelative("", out)) << "empty path";
    EXPECT_FALSE(SafeRelative("../x", out)) << "parent escape";
    EXPECT_FALSE(SafeRelative("a/../../x", out)) << "parent escape after a segment";
    EXPECT_FALSE(SafeRelative("/etc/passwd", out)) << "absolute path";
    EXPECT_FALSE(SafeRelative("a\\b", out));
    EXPECT_FALSE(SafeRelative(std::string("a\0b", 3), out)) << "embedded nul";
    EXPECT_FALSE(SafeRelative(std::string(241, 'a'), out)) << "overlong path";
    EXPECT_TRUE(!SafeRelative("a/", out) || out == fs::path("a/")) << "trailing separator does not escape";
}

TEST(ModSupport, EmbeddedManifest) {
    const std::string manifest = R"({"name":"demo"})";
    const std::string good =
        kHeader + CustomSection("other", "xx") + CustomSection("perlin_manifest", manifest);
    EXPECT_EQ(EmbeddedManifest(WriteTemp("good.wasm", good)), manifest)
        << "manifest after another custom section";

    EXPECT_TRUE(EmbeddedManifest(WriteTemp("none.wasm", kHeader + CustomSection("other", "xx"))).empty())
        << "module without a manifest";
    EXPECT_TRUE(EmbeddedManifest(WriteTemp("notwasm.wasm", "hello world, definitely not wasm")).empty())
        << "not a module";
    EXPECT_TRUE(EmbeddedManifest(WriteTemp("empty.wasm", "")).empty()) << "empty file";
    EXPECT_TRUE(EmbeddedManifest("/nonexistent/perlin/none.wasm").empty()) << "missing file";

    const std::string truncated = good.substr(0, good.size() - 4);
    EXPECT_TRUE(EmbeddedManifest(WriteTemp("trunc.wasm", truncated)).empty()) << "truncated section";

    const std::string maxManifest(64u << 10, 'm');
    EXPECT_EQ(
        EmbeddedManifest(WriteTemp("limit.wasm", kHeader + CustomSection("perlin_manifest", maxManifest))),
        maxManifest)
        << "manifest at the byte limit";
    EXPECT_TRUE(EmbeddedManifest(
                    WriteTemp("over.wasm", kHeader + CustomSection("perlin_manifest", maxManifest + "x")))
                    .empty())
        << "manifest one byte over the limit";

    std::string sections = kHeader;
    for (int i = 0; i < 255; ++i)
        sections += CustomSection("other", "");
    const auto manifestSection = CustomSection("perlin_manifest", manifest);
    EXPECT_EQ(EmbeddedManifest(WriteTemp("last.wasm", sections + manifestSection)), manifest)
        << "manifest in the last inspected section";
    EXPECT_TRUE(
        EmbeddedManifest(WriteTemp("later.wasm", sections + CustomSection("other", "") + manifestSection))
            .empty())
        << "manifest beyond the section scan limit";

    const std::string huge = kHeader + CustomSection("perlin_manifest", std::string(70u << 10, 'x'));
    EXPECT_TRUE(EmbeddedManifest(WriteTemp("huge.wasm", huge)).empty())
        << "manifest over the size cap is ignored";
}

TEST(ModSupport, ReadsFiles) {
    std::vector<uint8_t> bytes;
    EXPECT_FALSE(ReadFile("/nonexistent/perlin/none.wasm", bytes)) << "read of a missing file fails";
    EXPECT_FALSE(ReadFile(WriteTemp("zero.bin", ""), bytes)) << "read of an empty file fails";
    EXPECT_TRUE(ReadFile(WriteTemp("some.bin", "abc"), bytes));
    EXPECT_EQ(bytes.size(), 3);

    EXPECT_GT(UnixMs(), 1'600'000'000'000) << "unix time is in milliseconds";
}
