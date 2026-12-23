#include "world/level/structure/Structures.hpp"
#include "world/level/structure/Templates.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace perlin::server::structure;
struct Observation {
    int64_t seed;
    int chunkX, chunkZ;
    bool fortress;
};
// Actual BDS /locate observations; see fixtures/bds_1.26.66.1_nether_structure_locations.json.
static constexpr Observation observations[] = {
    {1, -21, 5, true},    {1, 23, 9, false},     {1, 37, -17, true},   {1, 39, 16, false},
    {1, -12, 36, false},  {1, -81, -9, false},   {1, -29, -49, true},  {1, 2, -35, false},
    {1, 38, 34, true},    {1, 82, 64, false},    {1, -35, -77, true},  {1, -82, -72, false},
    {1, 82, -100, true},  {1, 90, -96, false},   {1, -54, 62, true},   {1, -99, 103, false},
    {42, -30, -17, true}, {42, 24, 18, false},   {42, 62, -19, true},  {42, 32, 14, false},
    {42, -29, 31, true},  {42, 0, 44, false},    {42, -45, 17, false}, {42, 21, -41, false},
    {42, 110, 13, true},  {42, 70, 61, false},   {42, -65, -18, true}, {42, -77, -89, false},
    {42, 78, -104, true}, {42, 85, -129, false}, {42, -108, 73, true}, {42, -114, 112, false},
};
static int Region(int chunk) {
    return chunk / 30 - (chunk % 30 < 0 ? 1 : 0);
}
int main() {
    for (const auto& o : observations) {
        const auto got = NetherComplexInRegion(o.seed, Region(o.chunkX), Region(o.chunkZ));
        if (got.chunkX != o.chunkX || got.chunkZ != o.chunkZ || got.fortress != o.fortress) {
            std::cerr << "BDS Nether structure location mismatch: seed " << o.seed << " chunk " << o.chunkX
                      << ',' << o.chunkZ << '\n';
            return 1;
        }
    }
    std::cout << "Nether complex candidate starts and types: 32/32 BDS locate observations match\n";
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() /
                      ("perlite-bastion-pools-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    } cleanup{root};
    for (const std::string name :
         {"bastion/treasure/walls/outer__bottom", "bastion/treasure/walls/outer__top",
          "bastion/treasure/walls/inner__top", "bastion/units/stages/stage_0_0",
          "bastion/units/stages/stage_1_0", "bastion/hoglin_stable/large_stables/inner_0",
          "bastion/hoglin_stable/large_stables/outer_0",
          "bastion/hoglin_stable/starting_pieces/stairs_0_mirrored",
          "bastion/hoglin_stable/starting_pieces/starting_stairs_0", "bastion/blocks/gold",
          "custom/walls/outer__top"}) {
        auto file = root / (name + ".nbt");
        fs::create_directories(file.parent_path());
        std::ofstream(file).put('x'); // Only discovery, not NBT parsing.
    }
    TemplateStore store(root.string());
    const auto check = [&](std::string_view pool, std::vector<std::string> expected) {
        if (store.Pool(pool) == expected)
            return true;
        std::cerr << "Incorrect logical pool resolution: " << pool << '\n';
        return false;
    };
    if (!check("minecraft:bastion/treasure/walls/outer",
               {"bastion/treasure/walls/outer__bottom", "bastion/treasure/walls/outer__top"}) ||
        !check("bastion/units/stages/stage_0", {"bastion/units/stages/stage_0_0"}) ||
        !check("bastion/hoglin_stable/large_stables/inner",
               {"bastion/hoglin_stable/large_stables/inner_0"}) ||
        !check("bastion/hoglin_stable/mirrored_starting_pieces",
               {"bastion/hoglin_stable/starting_pieces/stairs_0_mirrored"}) ||
        !check("bastion/hoglin_stable/starting_pieces",
               {"bastion/hoglin_stable/starting_pieces/starting_stairs_0"}) ||
        !check("bastion/blocks/gold", {"bastion/blocks/gold"}) || !check("custom/walls/outer", {}))
        return 1;
    std::cout << "Bastion logical pools: 7/7 discovery cases passed\n";
}
