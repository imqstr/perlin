// Check that BDS actually persisted the requested terrain, not merely loaded it in RAM.
// Runs against a stopped world/copy; LevelDB takes an exclusive lock and may update its files.
#include "world/level/storage/WorldStorage.hpp"
#include "world/level/storage/LevelDb.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "util/Json.hpp"
#include "util/LevelDat.hpp"
#include "support/ReferenceTerrain.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace perlin::server;
namespace fs = std::filesystem;

namespace {
    struct Mismatches {
        size_t names = 0, states = 0, liquids = 0, biomes = 0;
        bool Any() const {
            return names || states || liquids || biomes;
        }
    };

    Mismatches CompareColumn(ChunkPos pos, DimensionRange range, const ChunkColumn& reference,
                             const ChunkColumn& actual) {
        const auto& registry = BlockRegistry::Instance();
        Mismatches errors;
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = range.minY; y <= range.MaxY(); ++y) {
                    const auto describe = [&](std::string_view kind, const auto& want, const auto& got) {
                        std::cout << kind << " at (" << pos.x * 16 + x << ',' << y << ',' << pos.z * 16 + z
                                  << ") BDS " << want << " Perlite " << got << '\n';
                    };
                    const auto want = reference.Get(x, y, z), got = actual.Get(x, y, z);
                    if (want != got) {
                        if (registry.Name(want) != registry.Name(got)) {
                            if (++errors.names <= 3)
                                describe("block", registry.Name(want), registry.Name(got));
                        } else if (++errors.states <= 3) {
                            describe("state", BlockCatalog::Instance().StateText(want),
                                     BlockCatalog::Instance().StateText(got));
                        }
                    }
                    const auto wet = reference.GetLiquid(x, y, z), liquid = actual.GetLiquid(x, y, z);
                    if (wet != liquid && ++errors.liquids <= 3)
                        describe("liquid", BlockCatalog::Instance().StateText(wet),
                                 BlockCatalog::Instance().StateText(liquid));
                    const int biome = reference.BlockNetBiome(x, y, z),
                              generated = actual.BlockNetBiome(x, y, z);
                    if (biome != generated && ++errors.biomes <= 3)
                        describe("biome", biome, generated);
                }
        return errors;
    }
}

int main(int argc, char** argv) {
    const bool compare = argc == 5 && std::string_view(argv[3]) == "--compare";
    if (argc != 3 && !compare) {
        std::cerr << "usage: bedrock_saved_region_check DATA WORLD [--compare PACK]\n";
        return 1;
    }
    const fs::path data(argv[1]), world(argv[2]);
    std::string error;
    if (!BlockCatalog::Instance().Load((data / "blocks/block_states.json").string(),
                                       (data / "blocks/block_destroy.tsv").string(), error)) {
        std::cerr << error << '\n';
        return 1;
    }
    std::ifstream in(world / "perlite-bds-pregen.json");
    const auto document = perlin::json::Document::Parse(std::string(std::istreambuf_iterator<char>(in), {}));
    const perlin::json::View manifest = perlin::json::Root(document);
    if (!in || !document) {
        std::cerr << "Missing or invalid pregeneration manifest\n";
        return 1;
    }
    const auto& bounds = manifest["chunks"];
    const auto dimName = manifest["dimension"].str();
    const int dim = dimName == "overworld" ? kOverworld
                    : dimName == "nether"  ? kNether
                    : dimName == "the_end" ? kEnd
                                           : -1;
    if (dim < 0 || !bounds.isArray() || bounds.size() != 4) {
        std::cerr << "Invalid region\n";
        return 1;
    }
    std::array<int, 4> coords{};
    for (int i = 0; i < 4; ++i) {
        const auto n = bounds[i].int64(INT64_MIN);
        if (n < -1874990 || n > 1874990)
            return 1;
        coords[i] = static_cast<int>(n);
    }
    auto [x0, z0, x1, z1] = coords;
    if (x1 < x0 || z1 < z0 || (int64_t(x1) - x0 + 1) * (int64_t(z1) - z0 + 1) > 65536)
        return 1;
    if (!fs::is_regular_file(world / "db" / "CURRENT")) {
        std::cerr << "Missing world database\n";
        return 1;
    }
    LevelDb db;
    if (!db.Open((world / "db").string(), error)) {
        std::cerr << error << '\n';
        return 1;
    }
    std::unique_ptr<TerrainBackend> backend;
    if (compare) {
        perlin::nbt::Value level;
        uint32_t storageVersion = 0;
        LevelInfo info;
        if (manifest["server_version"].str() != "1.26.66.1" ||
            !perlin::ReadLevelDat(world / "level.dat", level, storageVersion) ||
            !fs::is_directory(fs::path(argv[4]) / "structures")) {
            std::cerr
                << "Comparison requires a BDS 1.26.66.1 capture, readable level.dat and imported pack\n";
            return 1;
        }
        WorldStorage::ReadLevelTags(level, info);
        backend =
            test::ReferenceBackend(data.string(), argv[4], info.seed, dim, info.generateStructures, error);
        if (!backend) {
            std::cerr << error << '\n';
            return 1;
        }
        std::cout << "Comparing saved " << dimName << " seed " << static_cast<int64_t>(info.seed) << '\n';
    }
    const auto range = RangeOf(dim);
    size_t checked = 0, failed = 0;
    size_t different = 0;
    std::array<uint16_t, kCells> cells{}, liquid{};
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            ChunkPos pos{x, z};
            std::string value;
            ChunkColumn column;
            auto key = [&](uint8_t tag) {
                return WorldStorage::ChunkKey(dim, pos, tag);
            };
            bool ok = (db.Get(key(44), value) || db.Get(key(118), value)) && !value.empty();
            ok = ok && db.Get(key(54), value) && value == std::string("\x02\0\0\0", 4);
            ok = ok && db.Get(key(43), value) && WorldStorage::DecodeBiomeData(value, dim, column);
            for (int s = 0; ok && s < range.SectionCount(); ++s) {
                auto sub = key(47);
                sub.push_back(static_cast<char>(static_cast<int8_t>((range.minY >> 4) + s)));
                bool missing = false;
                if (!db.Get(sub, value, missing)) {
                    ok = missing;
                    continue;
                } // absent air section is valid
                uint16_t uniform = 0;
                bool single = false, hasLiquid = false;
                ok = WorldStorage::DecodeSubChunk(value, cells.data(), uniform, single, liquid.data(),
                                                  &hasLiquid);
                if (ok && compare) {
                    const int section = range.FirstSection() + s;
                    if (single)
                        column.FillSection(section, uniform);
                    else
                        column.SetSection(section, cells.data());
                    if (hasLiquid)
                        column.SetLiquidSection(section, liquid.data());
                }
            }
            if (!ok) {
                if (failed < 32)
                    std::cerr << "Missing, unfinished or unreadable chunk " << x << ',' << z << '\n';
                ++failed;
            } else {
                ++checked;
                if (backend) {
                    const auto generated = test::ReferenceColumn(*backend, pos, true);
                    auto errors = CompareColumn(pos, range, column, generated);
                    different += errors.Any();
                    std::cout << "chunk (" << x << ',' << z << "), " << 256 * range.height
                              << " positions, wrong names " << errors.names << ", same name wrong states "
                              << errors.states << ", wrong liquid permutations " << errors.liquids
                              << ", wrong biomes " << errors.biomes << '\n';
                }
            }
        }
    std::cout << checked << " complete, readable BDS chunks; " << failed << " failed\n";
    return failed ? 2 : different ? 3 : 0;
}
