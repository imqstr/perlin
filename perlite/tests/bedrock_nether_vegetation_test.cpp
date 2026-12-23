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

// Independent full-column BDS observations for a crimson forest. Keep the
// per-plant union separate from common air and netherrack. These lower bounds
// guard the observed improvement, not an assertion of complete parity.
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
    const auto path =
        data.parent_path() / "tests/fixtures/bds_1.26.66.1_seed1_chunk5_4_nether_none_full.json";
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
    constexpr std::array<std::string_view, 6> names{"minecraft:crimson_roots",     "minecraft:crimson_fungus",
                                                    "minecraft:warped_fungus",     "minecraft:crimson_stem",
                                                    "minecraft:nether_wart_block", "minecraft:shroomlight"};
    std::array<int, names.size()> matched{}, total{};
    int cells = 0;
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
                for (size_t i = 0; i < names.size(); ++i) {
                    total[i] += want == names[i] || got == names[i];
                    matched[i] += want == names[i] && got == names[i];
                }
                ++cells;
            }
        }
    }
    if (cells != 16 * 16 * 128)
        return 6;
    for (size_t i = 0; i < names.size(); ++i)
        std::cout << names[i] << ": " << matched[i] << '/' << total[i] << " marker union\n";
    if (matched[0] < 53 || matched[1] < 5 || matched[2] < 1 || total[0] > 68 || total[1] > 9 || total[2] > 1)
        return 7;
    // The cap reconstruction improved this BDS observation from 51/112 stems,
    // 112/886 wart blocks and 1/65 shroomlights, while keeping the small plants.
    // Native forest surface calibration changes the valid growth sites. On this
    // fixture the stems regress from 64/115 to 59/123, but the six marker totals
    // improve from 307/871 to 319/856. Keep independent bounds, including the
    // improved wart cap, and expose the stem regression rather than hiding it.
    if (matched[3] < 59 || matched[4] < 192 || matched[5] < 4 || total[3] > 123 || total[4] > 632 ||
        total[5] > 30)
        return 8;
    int sumMatched = 0, sumTotal = 0;
    for (size_t i = 0; i < names.size(); ++i) {
        sumMatched += matched[i];
        sumTotal += total[i];
    }
    if (sumMatched < 319 || sumTotal > 856)
        return 9;
    std::cout << "Nether small and giant fungus regression and deterministic replay passed\n";
}
