#include "world/level/structure/Structures.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <tuple>

namespace fs = std::filesystem;
using namespace perlin::server;
using namespace perlin::server::structure;

// Write a small, synthetic big-endian template, not a redistributed game asset.
static void WriteTemplate(const fs::path& path) {
    std::ofstream out(path, std::ios::binary);
    auto u8 = [&](unsigned v) {
        out.put(static_cast<char>(v & 255));
    };
    auto u32 = [&](unsigned v) {
        for (int s = 24; s >= 0; s -= 8)
            u8(v >> s);
    };
    auto text = [&](std::string_view s) {
        u8(static_cast<unsigned>(s.size() >> 8));
        u8(static_cast<unsigned>(s.size()));
        out.write(s.data(), s.size());
    };
    auto tag = [&](unsigned t, std::string_view name) {
        u8(t);
        text(name);
    };
    auto ints = [&](std::string_view name, unsigned x, unsigned y, unsigned z) {
        tag(9, name);
        u8(3);
        u32(3);
        u32(x);
        u32(y);
        u32(z);
    };
    tag(10, "");
    ints("size", 9, 7, 9);
    tag(9, "palette");
    u8(10);
    u32(2);
    tag(8, "Name");
    text("minecraft:obsidian");
    u8(0);
    tag(8, "Name");
    text("minecraft:air");
    u8(0);
    tag(9, "blocks");
    u8(10);
    u32(2);
    ints("pos", 2, 2, 3);
    tag(3, "state");
    u32(0);
    u8(0);
    ints("pos", 3, 2, 4);
    tag(3, "state");
    u32(1);
    u8(0);
    u8(0);
}

int main(int argc, char** argv) {
    if (argc != 2)
        return 1;
    const fs::path data(argv[1]);
    std::string error;
    if (!BlockCatalog::Instance().Load((data / "blocks/block_states.json").string(),
                                       (data / "blocks/block_destroy.tsv").string(), error)) {
        std::cerr << error << '\n';
        return 2;
    }
    const auto state = ParseState("minecraft:oak_stairs[facing=north,shape=inner_left]");
    const auto mirror = MirroredZ(state);
    if (mirror.Get("facing") != "south" || mirror.Get("shape") != "inner_right" ||
        MirroredZ(mirror).Text() != state.Text() || Rotated(mirror, 2).Get("facing") != "north")
        return 3;
    if (MirroredZ(ParseState("minecraft:rail[shape=north_east]")).Get("shape") != "south_east" ||
        MirroredZ(ParseState("minecraft:oak_sign[rotation=0]")).Get("rotation") != "8")
        return 4;

    const auto temp =
        fs::temp_directory_path() /
        ("perlite-portal-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    } cleanup{temp};
    fs::create_directories(temp / "ruined_portal");
    WriteTemplate(temp / "ruined_portal/portal_7.nbt");
    auto store = std::make_shared<TemplateStore>(temp.string());
    int plains = -1;
    for (int i = 0; i < vanilla::kBiomeCount; ++i)
        if (std::string_view(vanilla::kBiomes[i].java) == "plains") {
            plains = i;
            break;
        }
    if (plains < 0)
        return 5;
    WorldProbe probe;
    probe.seed = 1;
    probe.surface = probe.ground = probe.generatedGround = [](int, int) {
        return 47;
    };
    probe.biome = [plains](int, int, int) {
        return plains;
    };
    StructureGenerator gen(store, probe);
    const auto starts = gen.StartsNear(2, 23);
    const auto it = std::ranges::find_if(starts, [](const auto& s) {
        return s->type == "ruined_portal";
    });
    if (it == starts.end())
        return 6;
    const auto& start = **it;
    if (start.chunkX != 3 || start.chunkZ != 23 || start.pieces.size() != 1)
        return 7;
    const auto& p = start.pieces.front();
    if (p.tmpl->name != "ruined_portal/portal_7" || p.turns != 2 || !p.mirrorZ || p.x != 48 || p.y != -44 ||
        p.z != 368 || p.legacy)
        return 8;
    const auto rack = BlockCatalog::Instance().DefaultBlock("minecraft:netherrack");
    const auto magma = BlockCatalog::Instance().DefaultBlock("minecraft:magma");
    std::set<std::tuple<int, int, int>> occupied;
    bool west = false, east = false;
    for (const auto& b : start.foundation) {
        if (!start.box.Inside(b.x, b.y, b.z) || b.y < -53 || b.y > -44 ||
            (b.block != rack && b.block != magma) || !occupied.emplace(b.x, b.y, b.z).second)
            return 9;
        west |= b.x >= 32 && b.x < 48 && b.z >= 368 && b.z < 384;
        east |= b.x >= 48 && b.x < 64 && b.z >= 368 && b.z < 384;
    }
    if (!west || !east || occupied.size() < 400)
        return 10;
    const auto stone = BlockCatalog::Instance().DefaultBlock("minecraft:stone");
    auto fill = [&](ChunkColumn& c) {
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = -64; y < 47; ++y)
                    c.Set(x, y, z, stone);
    };
    ChunkColumn a, b, a2, b2;
    fill(a);
    fill(b);
    fill(a2);
    fill(b2);
    gen.Place(2, 23, a);
    gen.Place(3, 23, b);
    StructureGenerator reverse(store, probe);
    reverse.Place(3, 23, b2);
    reverse.Place(2, 23, a2);
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z)
            for (int y = -64; y < 320; ++y)
                if (a.Get(x, y, z) != a2.Get(x, y, z) || b.Get(x, y, z) != b2.Get(x, y, z))
                    return 11;
    if (a.Get(14, -42, 3) != BlockCatalog::Instance().DefaultBlock("minecraft:obsidian") ||
        a.Get(13, -42, 4) != BlockRegistry::kAir)
        return 12;
    for (const auto& f : start.foundation) {
        if (f.z < 368 || f.z >= 384)
            continue;
        if (f.x >= 32 && f.x < 48 && a.Get(f.x - 32, f.y, f.z - 368) != f.block)
            return 13;
        if (f.x >= 48 && f.x < 64 && b.Get(f.x - 48, f.y, f.z - 368) != f.block)
            return 14;
    }
    std::cout
        << "Portal seed, burial, mirror, rotation, air clearing and deterministic cross-chunk foundation passed\n";
}
