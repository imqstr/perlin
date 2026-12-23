#include "world/level/levelgen/vanilla/VanillaDimension.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "util/Json.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

// Compare the complete outer End chunks against Script API observations,
// including the small floating island and chorus plants. The dragon-fight
// fixture is handled separately because crystal fire is an entity-side effect.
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
    int chunks = 0, positions = 0, stateChunks = 0, statePositions = 0;
    for (const auto& directory :
         {data.parent_path() / "tests/fixtures", data.parent_path() / "tests/fixtures/permutations"})
        for (const auto& entry : fs::directory_iterator(directory)) {
            const auto filename = entry.path().filename().string();
            if (!filename.starts_with("bds_1.26.66.1_") || !filename.ends_with("_the_end_none_full.json"))
                continue;
            std::ifstream file(entry.path());
            const std::string contents((std::istreambuf_iterator<char>(file)), {});
            const auto document = perlin::json::Document::Parse(contents, false, &error);
            const perlin::json::View reference = perlin::json::Root(document);
            if (!file || !document)
                return 3;
            const bool stateFixture = reference["permutation_palette"].isArray();
            struct Permutation {
                std::string name;
                StateList states;
            };
            std::vector<Permutation> palette;
            if (stateFixture) {
                for (const auto& entry : reference["permutation_palette"].items()) {
                    Permutation p{entry[size_t{0}].str(), {}};
                    const auto& props = entry[size_t{1}];
                    if (p.name.empty() || !props.isObject())
                        return 8;
                    for (const auto& [key, v] : props.members()) {
                        if (v.isBool())
                            p.states.emplace_back(key, v.boolean());
                        else if (v.isNumber())
                            p.states.emplace_back(key, static_cast<int32_t>(v.int64()));
                        else if (v.isString())
                            p.states.emplace_back(key, v.str());
                        else
                            return 8;
                    }
                    palette.push_back(std::move(p));
                }
            }
            ServerConfig cfg;
            cfg.seed = reference["seed"].int64();
            cfg.dataDir = data.string();
            cfg.generateStructures = false;
            const ChunkPos center{static_cast<int>(reference["chunk"][size_t{0}].int64()),
                                  static_cast<int>(reference["chunk"][size_t{1}].int64())};
            auto backend = vanilla::VanillaDimensionBackend::Create(cfg, kEnd, error);
            if (!backend) {
                std::cerr << error << '\n';
                return 4;
            }
            std::array<ChunkPos, kDecorationArea> origins{};
            std::array<ChunkColumn, kDecorationArea> raw{};
            const ChunkColumn* region[kDecorationArea]{};
            for (int dz = -kDecorationReach; dz <= kDecorationReach; ++dz)
                for (int dx = -kDecorationReach; dx <= kDecorationReach; ++dx) {
                    const int slot = DecorationSlot(dx, dz);
                    origins[slot] = {center.x + dx, center.z + dz};
                    region[slot] = &raw[slot];
                }
            backend->Generate(origins, raw);
            auto out = raw[DecorationSlot(0, 0)].Clone();
            backend->Decorate(center, region, out);
            int count = 0;
            for (const auto& column : reference["columns"].items()) {
                const int x = static_cast<int>(column[size_t{0}].int64());
                const int z = static_cast<int>(column[size_t{1}].int64());
                for (const auto& run : column[size_t{2}].items()) {
                    const auto index = run[size_t{2}].int64(-1);
                    if (stateFixture && (index < 0 || static_cast<size_t>(index) >= palette.size()))
                        return 8;
                    const auto want =
                        stateFixture ? palette[static_cast<size_t>(index)].name : run[size_t{2}].str();
                    for (int y = static_cast<int>(run[size_t{0}].int64()); y <= run[size_t{1}].int64(); ++y) {
                        const auto block = out.Get(x & 15, y, z & 15);
                        const auto got = BlockRegistry::Instance().Name(block);
                        if (want != got) {
                            std::cerr << filename << ": " << x << ',' << y << ',' << z << " expected " << want
                                      << " got " << got << '\n';
                            return 5;
                        }
                        if (stateFixture) {
                            auto gotStates = BlockRegistry::Instance().States(block);
                            std::sort(gotStates.begin(), gotStates.end(), [](const auto& a, const auto& b) {
                                return a.first < b.first;
                            });
                            if (gotStates != palette[static_cast<size_t>(index)].states) {
                                std::cerr << filename << ": block states differ at " << x << ',' << y << ','
                                          << z << '\n';
                                return 9;
                            }
                        }
                        ++count;
                    }
                }
            }
            if (count != 16 * 16 * 256)
                return 6;
            if (stateFixture) {
                statePositions += count;
                ++stateChunks;
            } else {
                positions += count;
                ++chunks;
            }
        }
    if (chunks != 13 || stateChunks != 8)
        return 7;
    std::cout << "End decoration: " << positions << " primary IDs exactly match BDS across " << chunks
              << " full chunks\n";
    std::cout << "End decoration: " << statePositions << " permutations exactly match BDS across "
              << stateChunks << " full chunks\n";
}
