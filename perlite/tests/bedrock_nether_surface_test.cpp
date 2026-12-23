#include "world/level/levelgen/vanilla/VanillaDimension.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "util/Json.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>

// Full BDS reference columns in three independent seeds guard both capped
// material selection and variable depth at positive and negative coordinates.
int main(int argc, char** argv) {
    using namespace perlin::server;
    namespace fs = std::filesystem;
    if (argc != 2)
        return 1;
    const fs::path data(argv[1]);
    std::string error;
    if (!BlockCatalog::Instance().Load((data / "blocks/block_states.json").string(),
                                       (data / "blocks/block_destroy.tsv").string(), error)) {
        std::cerr << error << '\n';
        return 2;
    }
    struct Case {
        const char* name;
        int minimum;
    };
    constexpr std::array cases{Case{"bds_1.26.66.1_seed42_chunk-4_5_nether_none_full.json", 32730},
                               Case{"bds_1.26.66.1_seed17_chunk7_-9_nether_none_full.json", 32550},
                               Case{"bds_1.26.66.1_seed12345_chunk-12_11_nether_none_full.json", 32620},
                               Case{"bds_1.26.66.1_seed42_chunk0_0_nether_none_full.json", 32520}};
    for (const auto& [name, minimum] : cases) {
        const auto path = data.parent_path() / "tests/fixtures" / name;
        std::ifstream file(path);
        const std::string contents((std::istreambuf_iterator<char>(file)), {});
        const auto document = perlin::json::Document::Parse(contents, false, &error);
        const perlin::json::View reference = perlin::json::Root(document);
        if (!file || !document)
            return 3;
        ServerConfig cfg;
        cfg.seed = reference["seed"].int64();
        cfg.dataDir = data.string();
        cfg.generateStructures = false;
        auto backend = vanilla::VanillaDimensionBackend::Create(cfg, kNether, error);
        if (!backend) {
            std::cerr << error << '\n';
            return 4;
        }
        const ChunkPos center{static_cast<int>(reference["chunk"][size_t{0}].int64()),
                              static_cast<int>(reference["chunk"][size_t{1}].int64())};
        std::array<ChunkPos, kDecorationArea> positions{};
        std::array<ChunkColumn, kDecorationArea> columns{};
        const ChunkColumn* region[kDecorationArea]{};
        for (int dz = -kDecorationReach; dz <= kDecorationReach; ++dz)
            for (int dx = -kDecorationReach; dx <= kDecorationReach; ++dx) {
                const int slot = DecorationSlot(dx, dz);
                positions[slot] = {center.x + dx, center.z + dz};
                region[slot] = &columns[slot];
            }
        backend->Generate(positions, columns);
        auto out = columns[DecorationSlot(0, 0)].Clone();
        auto repeat = columns[DecorationSlot(0, 0)].Clone();
        backend->Decorate(center, region, out);
        backend->Decorate(center, region, repeat);
        int matched = 0, cells = 0, soil = 0, soilMatched = 0;
        for (const auto& column : reference["columns"].items()) {
            const int x = static_cast<int>(column[size_t{0}].int64()) & 15,
                      z = static_cast<int>(column[size_t{1}].int64()) & 15;
            for (const auto& run : column[size_t{2}].items()) {
                const auto want = run[size_t{2}].str();
                for (int y = static_cast<int>(run[size_t{0}].int64()); y <= run[size_t{1}].int64(); ++y) {
                    const auto block = out.Get(x, y, z);
                    if (block != repeat.Get(x, y, z))
                        return 5;
                    const auto got = BlockRegistry::Instance().Name(block);
                    matched += got == want;
                    if (want == "minecraft:soul_soil") {
                        ++soil;
                        soilMatched += got == want;
                    }
                    ++cells;
                }
            }
        }
        std::cout << name << ": " << matched << '/' << cells << "; expected soul soil " << soilMatched << '/'
                  << soil << '\n';
        if (cells != 32768 || matched < minimum || soilMatched != soil)
            return 6;
    }
    // Compare the raw material directly below the bedrock roof. Unlike the
    // decorated interiors, these cells isolate the forest surface adjustment.
    constexpr std::array forestCases{
        "bds_1.26.66.1_seed1_chunk-21_5_nether_fortress_full.json",
        "bds_1.26.66.1_seed1_chunk5_4_nether_none_full.json",
        "bds_1.26.66.1_seed1_chunk23_9_nether_bastion_remnant_full.json",
        "permutations/bds_1.26.66.1_seed1_chunk23_10_nether_bastion_remnant_full.json",
        "bds_1.26.66.1_seed42_chunk32_14_nether_bastion_remnant_full.json"};
    int roofColumns = 0, roofWart = 0;
    for (const auto* name : forestCases) {
        std::ifstream file(data.parent_path() / "tests/fixtures" / name);
        const std::string contents((std::istreambuf_iterator<char>(file)), {});
        const auto document = perlin::json::Document::Parse(contents, false, &error);
        const perlin::json::View reference = perlin::json::Root(document);
        if (!file || !document)
            return 7;
        ServerConfig cfg;
        cfg.seed = reference["seed"].int64();
        cfg.dataDir = data.string();
        cfg.generateStructures = false;
        auto backend = vanilla::VanillaDimensionBackend::Create(cfg, kNether, error);
        if (!backend) {
            std::cerr << error << '\n';
            return 8;
        }
        const ChunkPos center{static_cast<int>(reference["chunk"][size_t{0}].int64()),
                              static_cast<int>(reference["chunk"][size_t{1}].int64())};
        std::array<ChunkPos, 1> positions{center};
        std::array<ChunkColumn, 1> raw{};
        backend->Generate(positions, raw);
        for (const auto& column : reference["columns"].items()) {
            const int x = static_cast<int>(column[size_t{0}].int64()) & 15,
                      z = static_cast<int>(column[size_t{1}].int64()) & 15;
            const auto runs = column[size_t{2}];
            const auto blockName = [&](perlin::json::View run) {
                const auto& key = run[size_t{2}];
                if (reference["permutation_palette"].isArray()) {
                    const auto index = key.int64(-1);
                    if (index < 0 || static_cast<size_t>(index) >= reference["permutation_palette"].size())
                        return std::string{};
                    return reference["permutation_palette"][static_cast<size_t>(index)][size_t{0}].str();
                }
                return key.str();
            };
            if (runs.size() < 2 || blockName(runs[runs.size() - 1]) != "minecraft:bedrock")
                return 9;
            const auto& roof = runs[runs.size() - 2];
            const auto y = static_cast<int>(roof[size_t{1}].int64());
            const bool want = blockName(roof) == "minecraft:nether_wart_block";
            const bool got =
                BlockRegistry::Instance().Name(raw[0].Get(x, y, z)) == "minecraft:nether_wart_block";
            if (want != got) {
                std::cerr << name << ": forest roof wart differs at " << x << ',' << y << ',' << z << '\n';
                return 10;
            }
            ++roofColumns;
            roofWart += want;
        }
    }
    if (roofColumns != 1280 || roofWart != 50)
        return 11;
    std::cout << "Forest roof wart positions: " << roofWart << " exact in " << roofColumns << " columns\n";
    std::cout << "Native Nether cap reference and deterministic replay checks passed\n";
}
