#include "world/level/levelgen/bedrock/Overworld.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include <filesystem>
#include <iostream>
#include <array>
#include <map>

// Run explicitly with the data directory and a locally imported BDS pack.
int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: bedrock_pack_integration_test <data-dir> <pack-dir>\n";
        return 1;
    }
    const std::filesystem::path data(argv[1]);
    auto& catalog = perlin::server::BlockCatalog::Instance();
    std::string error;
    if (!catalog.Load((data / "blocks/block_states.json").string(),
                      (data / "blocks/block_destroy.tsv").string(), error)) {
        std::cerr << error << '\n';
        return 1;
    }
    perlin::server::ServerConfig config;
    config.seed = 42;
    config.generator = "bedrock";
    config.vanillaPackResolved = true;
    config.resolvedVanillaPack = argv[2];
    auto backend = perlin::server::bedrock::OverworldBackend::Create(config, error);
    if (!backend || !backend->BedrockSpawns() || !backend->BedrockSpawns()->Size()) {
        std::cerr << "Bedrock backend or spawn rules unavailable: " << error << '\n';
        return 1;
    }
    std::cout << backend->BedrockSpawns()->Size() << " spawn conditions\n";
    int x, y, z;
    if (!backend->FindSpawn(x, y, z))
        return 2;
    std::cout << "spawn " << x << ',' << y << ',' << z << '\n';
    std::cout << backend->FeatureRuleCount() << " supported feature rules, "
              << backend->UnsupportedFeatureRuleCount() << " unsupported\n";
    std::cout << backend->NativeTemplateCount() << " decoded native structure templates\n";
    if (!backend->FeatureRuleCount() || !backend->Decorates())
        return 3;
    using namespace perlin::server;
    // Make a 6x5 raw region, so both adjacent destinations can be replayed.
    std::array<ChunkPos, 30> positions;
    std::array<ChunkColumn, 30> raw;
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -3; dx <= 2; ++dx)
            positions[(dz + 2) * 6 + dx + 3] = {dx, dz};
    backend->Generate(positions, raw);
    int changes = 0, nonair = 0;
    for (int cx : {0, -1}) {
        const ChunkColumn* region[kDecorationArea]{};
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx)
                region[DecorationSlot(dx, dz)] = &raw[(dz + 2) * 6 + cx + dx + 3];
        const auto& middle = *region[DecorationSlot(0, 0)];
        auto first = middle.Clone(), second = middle.Clone();
        backend->Decorate({cx, 0}, region, first);
        backend->Decorate({cx, 0}, region, second);
        std::map<std::string, int> added;
        for (int lx = 0; lx < 16; ++lx)
            for (int lz = 0; lz < 16; ++lz)
                for (int ly = kMinY; ly < kMinY + kHeight; ++ly) {
                    const auto b = first.Get(lx, ly, lz);
                    if (b != second.Get(lx, ly, lz) ||
                        first.GetLiquid(lx, ly, lz) != second.GetLiquid(lx, ly, lz))
                        return 4;
                    nonair += b != 0;
                    if (b != middle.Get(lx, ly, lz)) {
                        ++changes;
                        ++added[BlockRegistry::Instance().Name(b)];
                    }
                }
        std::cout << "chunk " << cx << ":";
        for (const auto& [name, n] : added)
            std::cout << ' ' << name << '=' << n;
        std::cout << '\n';
    }
    std::cout << "two chunks decorated deterministically: " << changes << " changed cells, " << nonair
              << " non-air blocks\n";
    int sx = 0, sz = 0;
    bool available = false;
    const bool found = backend->LocateStructure("village", 0, 0, 128, sx, sz, available);
    if (!available)
        return 5;
    if (found) {
        std::cout << "village located at " << sx << ',' << sz << '\n';
        // Generate the structure's central chunk with an independent 5x5 raw region.
        const ChunkPos centre{sx >> 4, sz >> 4};
        std::array<ChunkPos, kDecorationArea> ps;
        std::array<ChunkColumn, kDecorationArea> cols;
        const ChunkColumn* ptrs[kDecorationArea]{};
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx) {
                const int slot = DecorationSlot(dx, dz);
                ps[slot] = {centre.x + dx, centre.z + dz};
                ptrs[slot] = &cols[slot];
            }
        backend->Generate(ps, cols);
        const auto& middle = cols[DecorationSlot(0, 0)];
        auto village = middle.Clone();
        backend->Decorate(centre, ptrs, village);
        int builds = 0;
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = kMinY; y < kMinY + kHeight; ++y) {
                    auto id = village.Get(x, y, z);
                    if (id == middle.Get(x, y, z))
                        continue;
                    const std::string n = BlockRegistry::Instance().Name(id);
                    if (n.ends_with("_planks") || n.ends_with("_stairs") || n.ends_with("_door") ||
                        n == "minecraft:cobblestone" || n == "minecraft:grass_path")
                        ++builds;
                }
        std::cout << "village central chunk: " << builds << " changed construction blocks, "
                  << village.generated.size() << " generated extras\n";
    } else
        std::cout << "no village within search radius\n";
    return changes && nonair ? 0 : 6;
}
