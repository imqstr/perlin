#include "world/level/structure/CodeStructures.hpp"
#include "util/Json.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace perlin::server::structure;
int main(int argc, char** argv) {
    const auto root = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("data");
    const auto path = root.parent_path() / "tests/fixtures/bds_1.26.66.1_fortress_layouts.json";
    std::ifstream f(path);
    std::string contents((std::istreambuf_iterator<char>(f)), {});
    std::string err;
    const auto document = perlin::json::Document::Parse(contents, false, &err);
    const perlin::json::View json = perlin::json::Root(document);
    if (!f || !document) {
        std::cerr << "Failed to read " << path << ": " << err << '\n';
        return 1;
    }
    int total = 0, sites = 0;
    for (const auto& observation : json["observations"].items()) {
        WorldProbe probe;
        probe.seed = observation["seed"].int64();
        probe.dimension = 1;
        probe.minY = 0;
        probe.maxY = 127;
        const int cx = static_cast<int>(observation["chunk"][size_t{0}].int64()),
                  cz = static_cast<int>(observation["chunk"][size_t{1}].int64());
        Start start;
        auto random = WorldRandom::Legacy(probe.seed);
        if (!BuildFortress(random, probe, cx, cz, start))
            return 2;
        const auto pieces = observation["pieces"];
        if (start.pieces.size() != pieces.size()) {
            std::cerr << "Incorrect piece count at " << cx << ',' << cz << ": " << start.pieces.size()
                      << " vs " << pieces.size() << '\n';
            return 3;
        }
        for (size_t i = 0; i < pieces.size(); ++i) {
            const auto& expected = pieces[i];
            const auto& p = start.pieces[i];
            const int d = p.turns + (p.mirrorZ ? 2 : 0);
            const std::array<int, 6> b{p.box.x0, p.box.y0, p.box.z0, p.box.x1, p.box.y1, p.box.z1};
            bool ok = p.tmpl->name == "code/fortress_" + expected[size_t{0}].str() &&
                      d == expected[size_t{1}].int64();
            for (size_t j = 0; j < b.size(); ++j)
                ok &= b[j] == expected[j + 2].int64();
            if (!ok) {
                std::cerr << "Incorrect fortress piece " << i << " at " << cx << ',' << cz << '\n';
                return 4;
            }
            for (size_t j = 0; j < i; ++j)
                if (p.box.Intersects(start.pieces[j].box)) {
                    std::cerr << "Overlapping fortress pieces\n";
                    return 5;
                }
            ++total;
        }
        ++sites;
    }
    if (total != 912 || sites != 7)
        return 6;
    std::cout << "Fortress layouts: " << total
              << "/912 piece types, orientations and bounding boxes match BDS across " << sites << " sites\n";
}
