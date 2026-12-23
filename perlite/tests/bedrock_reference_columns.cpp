#include "support/ReferenceTerrain.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "util/Log.hpp"
#include <iostream>
#include <filesystem>
#include <array>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <unordered_map>

namespace {
    std::string DescribeBlock(uint16_t id, bool includeStates) {
        const auto& registry = perlin::server::BlockRegistry::Instance();
        std::string name = registry.Name(id);
        if (!includeStates)
            return name;
        std::ostringstream line;
        line << name << " {";
        bool first = true;
        for (const auto& [key, value] : registry.States(id)) {
            if (!first)
                line << ',';
            first = false;
            line << std::quoted(key) << ':';
            if (const auto* str = std::get_if<std::string>(&value))
                line << std::quoted(*str);
            else if (const auto* integer = std::get_if<int32_t>(&value))
                line << *integer;
            else
                line << std::boolalpha << std::get<bool>(value);
        }
        return line.str() + '}';
    }
}

// Output the primary block identifier at each reference position. The matching
// script compares this output with actual BDS Script API observations.
int main(int argc, char** argv) {
    using namespace perlin::server;
    std::ios::sync_with_stdio(false);
    const bool includeStates = argc > 1 && std::string_view(argv[argc - 1]) == "--block-states";
    if (includeStates)
        --argc;
    perlin::logSink = [](perlin::LogLevel, std::string_view, std::string_view text) {
        std::cerr << text << '\n';
    };
    if (argc != 3 && argc != 6 && argc != 7 && argc != 8 && argc != 9) {
        std::cerr
            << "usage: bedrock_reference_columns DATA PACK [SEED CHUNK_X CHUNK_Z [raw|decorated|structured|biomes [COLUMN_STEP [overworld|nether|the_end]]]] [--block-states]\n";
        return 1;
    }
    const std::filesystem::path data(argv[1]);
    std::string error;
    if (!BlockCatalog::Instance().Load((data / "blocks/block_states.json").string(),
                                       (data / "blocks/block_destroy.tsv").string(), error)) {
        std::cerr << error << '\n';
        return 2;
    }
    const auto seed = argc >= 6 ? std::stoll(argv[3]) : 42;
    const std::string_view mode = argc >= 7 ? argv[6] : "decorated";
    if (mode != "raw" && mode != "decorated" && mode != "structured" && mode != "biomes") {
        std::cerr << "unknown reference mode\n";
        return 1;
    }
    const std::string_view dimension = argc == 9 ? argv[8] : "overworld";
    if (dimension != "overworld" && dimension != "nether" && dimension != "the_end") {
        std::cerr << "unknown dimension\n";
        return 1;
    }
    const int dim = dimension == "nether" ? kNether : dimension == "the_end" ? kEnd : kOverworld;
    const int minY = dim == kOverworld ? kMinY : 0, maxY = dim == kOverworld ? kMinY + kHeight
                                                           : dim == kNether  ? 128
                                                                             : 256;
    const ChunkPos centre{argc >= 6 ? std::stoi(argv[4]) : 0, argc >= 6 ? std::stoi(argv[5]) : 0};
    if (std::abs(static_cast<int64_t>(centre.x)) > 1875000 ||
        std::abs(static_cast<int64_t>(centre.z)) > 1875000)
        return 1;
    auto backend = test::ReferenceBackend(data.string(), argv[2], seed, dim, mode == "structured", error);
    if (!backend) {
        std::cerr << error << '\n';
        return 2;
    }
    const int step = argc >= 8 ? std::stoi(argv[7]) : 4;
    if (step != 1 && step != 2 && step != 4)
        return 1;
    if (mode == "biomes") {
        if (dim != kNether)
            return 1;
        auto* nether = static_cast<vanilla::VanillaDimensionBackend*>(backend.get());
        for (int x = 0; x < 16; x += step)
            for (int z = 0; z < 16; z += step)
                for (int y = 0; y < 128; y += step) {
                    std::string name =
                        vanilla::kBiomes[nether->BiomeAt(centre.x * 16 + x, y, centre.z * 16 + z)].java;
                    if (name == "nether_wastes")
                        name = "hell";
                    if (name == "soul_sand_valley")
                        name = "soulsand_valley";
                    std::cout << centre.x * 16 + x << ' ' << y << ' ' << centre.z * 16 + z
                              << " minecraft:" << name << '\n';
                }
        return 0;
    }
    auto out = test::ReferenceColumn(*backend, centre, mode != "raw");
    std::unordered_map<uint16_t, std::string> descriptions;
    for (int x = 0; x < 16; x += step)
        for (int z = 0; z < 16; z += step)
            for (int y = minY; y < maxY; ++y) {
                const auto id = out.Get(x, y, z);
                auto [it, inserted] = descriptions.try_emplace(id);
                if (inserted)
                    it->second = DescribeBlock(id, includeStates);
                std::cout << centre.x * 16 + x << ' ' << y << ' ' << centre.z * 16 + z << ' ' << it->second
                          << '\n';
            }
}
