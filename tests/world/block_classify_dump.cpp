#include "util/EnvVar.hpp"
#include "client/systems/blocks/BlockLibrary.hpp"
#include "client/systems/blocks/BlockCollision.hpp"
#include "client/systems/resources/ServerBlocks.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace perlin {
    struct BlockClassifyProbe {
        using Info = LevelCollision::Info;
        static Info Classify(uint16_t id) {
            return LevelCollision::ClassifyVanilla(id, nullptr);
        }
    };
}

using namespace perlin;

const BlockAppearance& BlockLibrary::Look(int) const {
    std::abort();
}

namespace {
    uint64_t Mix(uint64_t hash, uint64_t value) {
        hash ^= value;
        hash *= 1099511628211ull;
        return hash;
    }

    uint64_t MixBits(uint64_t hash, double value) {
        uint64_t bits;
        static_assert(sizeof bits == sizeof value);
        std::copy_n(reinterpret_cast<const char*>(&value), sizeof bits, reinterpret_cast<char*>(&bits));
        return Mix(hash, bits);
    }

    uint64_t HashInfo(uint64_t hash, const BlockClassifyProbe::Info& info) {
        const auto& s = info.shape;
        hash = Mix(hash, static_cast<uint64_t>(info.kind));
        hash = Mix(hash, info.full);
        hash = MixBits(hash, s.friction);
        for (const uint64_t flag : {static_cast<uint64_t>(s.surface), static_cast<uint64_t>(s.fluid),
                                    static_cast<uint64_t>(s.fluidDepth), static_cast<uint64_t>(s.climbable),
                                    static_cast<uint64_t>(s.web), static_cast<uint64_t>(s.powderSnow),
                                    static_cast<uint64_t>(s.berryBush), static_cast<uint64_t>(s.honey),
                                    static_cast<uint64_t>(s.isAir), static_cast<uint64_t>(s.portal),
                                    static_cast<uint64_t>(static_cast<int>(s.bubbleColumn) + 128),
                                    static_cast<uint64_t>(static_cast<int>(s.scaffoldingStability) + 128),
                                    s.jumpProperties, static_cast<uint64_t>(s.randomOffset.has_value())})
            hash = Mix(hash, flag);
        hash = MixBits(hash, s.fluidLevel);
        hash = MixBits(hash, s.speedFactor);
        hash = Mix(hash, s.boxes.size());
        for (const auto& b : s.boxes)
            for (const double v : {b.x0, b.y0, b.z0, b.x1, b.y1, b.z1})
                hash = MixBits(hash, v);
        return hash;
    }
}

int main(int argc, char** argv) {
    if (argc != 5)
        return 2;
    const std::filesystem::path states = argv[1];
    const std::filesystem::path resources = argv[2];
    perlin::env::Set("PERLIN_RESOURCES", resources.string().c_str());
    perlin::env::Set("PERLIN_DATA_DIR", argv[3]);
    std::ifstream file(states);
    const std::string text((std::istreambuf_iterator<char>(file)), {});
    auto& palette = BlockPalette::Instance();
    if (!BlockRegistry::Instance().Load(text, "{}") || !palette.LoadVersions("{}"))
        return 3;
    palette.SetSequential(true);
    uint64_t hash = 1469598103934665603ull;
    size_t count = 0;
    const size_t sequenceCount = palette.SequenceCount();
    if (sequenceCount == 0 || palette.SequentialAir() < 0)
        return 4;
    size_t nonAir = 0;
    for (size_t r = 0; r < sequenceCount; r++) {
        const auto runtime = static_cast<int32_t>(r);
        const std::string expectedName = palette.RuntimeName(runtime);
        const uint16_t id = palette.InternRuntime(runtime);
        if (expectedName.empty() || BlockRegistry::Instance().Name(id) != expectedName ||
            (id == 0) != (expectedName == "minecraft:air")) {
            std::fprintf(stderr, "invalid sequential mapping at %zu: %s (local %u)\n", r,
                         expectedName.c_str(), static_cast<unsigned>(id));
            return 5;
        }
        const auto info = BlockClassifyProbe::Classify(id);
        if (info.shape.isAir != (id == 0)) {
            std::fprintf(stderr, "unexpected air classification at %zu (%s)\n", r, expectedName.c_str());
            return 6;
        }
        nonAir += id != 0;
        hash = HashInfo(hash, info);
        count++;
    }
    if (nonAir == 0)
        return 7;
    char actual[64];
    std::snprintf(actual, sizeof actual, "%zu %016llx", count, static_cast<unsigned long long>(hash));
    std::ifstream goldenFile(argv[4]);
    std::string expected;
    std::getline(goldenFile, expected);
    if (expected != actual) {
        std::fprintf(stderr, "block classification changed: expected '%s', got '%s'\n", expected.c_str(),
                     actual);
        return 1;
    }
    palette.SetSequential(false);
    constexpr int32_t missing = 19888;
    const auto unknown = palette.InternRuntime(missing);
    Level level;
    level.EnsureChunk(0, 0);
    level.SetBlock(1, 64, 1, unknown);
    LevelCollision world(level, nullptr);
    const auto air = world.QueryTerrain(1, 64, 1);
    if (!BlockRegistry::Instance().Name(unknown).empty() || !air.isAir || !air.Empty()) {
        std::fprintf(stderr, "an unknown block in a loaded chunk must behave like air\n");
        return 8;
    }
    std::vector<physics::Box> boxes{{0, 0, 0, 1, 1, 1}};
    if (world.Selection(1, 64, 1, boxes) || !boxes.empty()) {
        std::fprintf(stderr, "an unknown block must not intercept the targeting ray\n");
        return 11;
    }
    if (world.QueryTerrain(16, 64, 1).Empty()) {
        std::fprintf(stderr, "unloaded chunks must still block movement\n");
        return 9;
    }
    BlockRegistry::Instance().LearnName(missing, "minecraft:stone");
    const auto stone = world.QueryTerrain(1, 64, 1);
    if (stone.isAir || stone.Empty()) {
        std::fprintf(stderr, "learning a solid block must replace the temporary air collision\n");
        return 10;
    }
    if (!world.Selection(1, 64, 1, boxes) || boxes.empty()) {
        std::fprintf(stderr, "a learned stone block must become targetable\n");
        return 12;
    }
    constexpr int32_t customId = 19889;
    BlockRegistry::Instance().LearnName(customId, "test:chest");
    CustomBlockCollision chest;
    chest.base = {true, {{1.f / 16, 0, 1.f / 16, 15.f / 16, 14.f / 16, 15.f / 16}}};
    chest.selection = chest.base;
    level.SetBlock(1, 64, 1, palette.InternRuntime(customId));
    for (bool solid : {true, false}) {
        if (!solid)
            chest.base.boxes.clear();
        ServerBlocks::Instance().SetCollision("test:chest", chest);
        const auto shape = world.QueryTerrain(1, 64, 1);
        if (shape.isAir || shape.Empty() == solid || !world.Selection(1, 64, 1, boxes) || boxes.size() != 1 ||
            boxes[0].x0 != 1.0 / 16 || boxes[0].y1 != 14.0 / 16 || boxes[0].z1 != 15.0 / 16) {
            std::fprintf(stderr, "a custom block must retain its selection box independently of collision\n");
            return 13;
        }
    }
    BlockGeometry geometry;
    const auto pack = std::filesystem::path(argv[4]).parent_path() / "data/held_block";
    const auto fetch = [](const BlockGeometry::MaterialTexture&, const std::string&) {
        return 7;
    };
    geometry.AddCustom("test:chest", R"({
        "components": {
            "minecraft:geometry": "geometry.test.held",
            "minecraft:material_instances": {"*": {"texture": "test"}}
        },
        "permutations": [{
            "condition": "q.block_state('test:facing') == 2",
            "components": {"minecraft:geometry": "minecraft:geometry.full_block"}
        }]
    })",
                       {pack.string()}, "", fetch);
    BlockRegistry::Instance().LearnState(19890, "test:chest", {{"test:facing", int32_t{2}}});
    const auto held = geometry.ItemQuads("test:chest", customId);
    if (held.size() != 12 || held.front().tile != 7 || geometry.ItemQuads("test:chest", 0).size() != 12 ||
        geometry.ItemQuads("test:chest", missing).size() != 12 ||
        geometry.ItemQuads("test:chest", 19890).size() != 6 ||
        !geometry.ItemQuads("test:flat_item", customId).empty()) {
        std::fprintf(stderr, "held blocks must use their own geometry and matching state\n");
        return 14;
    }
    std::printf("block_classify %s\n", actual);
    return 0;
}
