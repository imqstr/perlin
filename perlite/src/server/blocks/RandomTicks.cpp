#include "server/blocks/RandomTicks.hpp"

#include "network/session/Session.hpp"
#include "server/Config.hpp"
#include "server/blocks/BlockDrops.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/Weather.hpp"
#include "server/player/PlayerList.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <algorithm>
#include <array>
#include <deque>
#include <unordered_set>
#include <utility>
#include <vector>

namespace perlin::server {
    namespace {
        using Growth = BlockRules::Growth;

        int State(uint16_t block, std::string_view key) {
            return bedrock::Blocks::Get().Int(block, key).value_or(0);
        }
        uint16_t With(uint16_t block, std::string_view key, StateValue value) {
            return bedrock::Blocks::Get().With(block, key, value);
        }
        uint16_t Named(const std::string& name) {
            return BlockCatalog::Instance().DefaultBlock(name);
        }

        std::string NextCopperStage(const std::string& full) {
            const std::string n = full.substr(full.find(':') + 1);
            const std::string next = n.starts_with("weathered_") ? "oxidized_" + n.substr(10)
                                     : n.starts_with("exposed_") ? "weathered_" + n.substr(8)
                                     : n == "copper_block"       ? "exposed_copper"
                                                                 : "exposed_" + n;
            return BlockCatalog::Instance().Knows("minecraft:" + next) ? "minecraft:" + next : std::string();
        }
    }

    RandomTicks::RandomTicks(const ServerConfig& config, const Dimensions& dimensions,
                             const PlayerList& players, LevelBlocks& blocks, const BlockRuleTable& table,
                             const GameRules& rules, const Weather& weather, BlockDrops& drops)
        : config(config), dimensions(dimensions), players(players), blocks(blocks), table(table),
          rules(rules), weather(weather), drops(drops) {}

    bool RandomTicks::Chance(int oneIn) {
        return oneIn <= 1 || rng() % static_cast<uint32_t>(oneIn) == 0;
    }

    const BlockRules& RandomTicks::RulesAt(const BlockPos& at) const {
        static const BlockRules kSolid{};
        const auto block = blocks.Read(at);
        return block ? table[*block] : kSolid;
    }

    void RandomTicks::Tick() {
        const int speed = rules.Value("randomtickspeed");
        const int radius = static_cast<int>(std::clamp<uint32_t>(config.tickDistance, 1, 12));
        for (int dimension = 0; speed > 0 && dimension < kDimensionCount; ++dimension) {
            const ChunkManager* world = dimensions.Loaded(dimension);
            if (!world)
                continue;
            std::vector<std::pair<int, int>> nearby;
            for (const Session* s : players.In(dimension)) {
                const int cx = static_cast<int>(std::floor(s->X())) >> 4;
                const int cz = static_cast<int>(std::floor(s->Z())) >> 4;
                for (int dx = -radius; dx <= radius; dx++)
                    for (int dz = -radius; dz <= radius; dz++)
                        nearby.emplace_back(cx + dx, cz + dz);
            }
            std::ranges::sort(nearby);
            nearby.erase(std::ranges::unique(nearby).begin(), nearby.end());
            const DimensionRange range = RangeOf(dimension);
            for (const auto& [cx, cz] : nearby) {
                const ChunkColumn* column = world->Column(cx, cz);
                if (!column)
                    continue;
                for (int i = 0; i < range.SectionCount() * speed; i++) {
                    const uint32_t r = rng();
                    const int x = static_cast<int>(r & 15), z = static_cast<int>((r >> 4) & 15);
                    const int y = range.minY + i / speed * 16 + static_cast<int>((r >> 8) & 15);
                    const uint16_t block = column->Get(x, y, z);
                    if (table[block].growth != Growth::None)
                        TickBlock({dimension, cx * 16 + x, y, cz * 16 + z}, block);
                }
            }
        }
    }

    void RandomTicks::TickBlock(const BlockPos& at, uint16_t block) {
        switch (table[block].growth) {
        case Growth::None:
            return;
        case Growth::Crop:
            return GrowCrop(at, block);
        case Growth::Stem:
            return GrowStem(at, block);
        case Growth::Farmland:
            return DryFarmland(at, block);
        case Growth::Sapling:
            return GrowSapling(at, block);
        case Growth::Grass:
        case Growth::Mycelium:
            return SpreadGrass(at, block);
        case Growth::Reeds:
        case Growth::Cactus:
            return GrowColumn(at, block);
        case Growth::Leaves:
            return DecayLeaves(at, block);
        case Growth::Berry:
            return Raise(at, block, "growth", 3, 5);
        case Growth::Wart:
            return Raise(at, block, "age", 3, 10);
        case Growth::Cocoa:
            return Raise(at, block, "age", 2, 5);
        case Growth::Kelp:
            return GrowKelp(at, block);
        case Growth::Copper:
            return AgeCopper(at, block);
        case Growth::Budding:
            return GrowAmethyst(at);
        }
    }

    void RandomTicks::Raise(const BlockPos& at, uint16_t block, const char* state, int limit, int oneIn) {
        const int value = State(block, state);
        if (value < limit && Chance(oneIn))
            blocks.Write(at, With(block, state, static_cast<int32_t>(value + 1)));
    }

    void RandomTicks::GrowCrop(const BlockPos& at, uint16_t block) {
        const uint16_t ground = blocks.Read(at.Down()).value_or(BlockRegistry::kAir);
        if (table[ground].growth == Growth::Farmland)
            Raise(at, block, "growth", 7, State(ground, "moisturized_amount") > 0 ? 3 : 6);
    }

    void RandomTicks::GrowStem(const BlockPos& at, uint16_t block) {
        if (State(block, "growth") < 7)
            return Raise(at, block, "growth", 7, 3);
        if (!Chance(3))
            return;
        const bool pumpkin = bedrock::Blocks::Get().NameIs(block, "minecraft:pumpkin_stem");
        const uint16_t fruit = Named(pumpkin ? "minecraft:pumpkin" : "minecraft:melon_block");
        for (int face = 2; face < 6; face++)
            if (const auto beside = blocks.Read(at.Beside(face));
                beside && bedrock::Blocks::Get().SameKind(*beside, fruit))
                return;
        const int face = 2 + static_cast<int>(rng() % 4);
        const BlockPos spot = at.Beside(face);
        if (!IsAir(spot) || !RulesAt(spot.Down()).Is(BlockRules::StemGround))
            return;
        blocks.Write(spot, fruit);
        blocks.Write(at, With(block, "facing_direction", static_cast<int32_t>(face)));
    }

    void RandomTicks::DryFarmland(const BlockPos& at, uint16_t block) {
        bool wet = weather.Raining() && at.dimension == kOverworld;
        for (int dx = -4; dx <= 4 && !wet; dx++)
            for (int dz = -4; dz <= 4 && !wet; dz++)
                for (int dy = 0; dy <= 1 && !wet; dy++)
                    wet = RulesAt(at.Offset(dx, dy, dz)).fluid == BlockRules::Fluid::Water;
        const int moisture = State(block, "moisturized_amount");
        if (wet) {
            if (moisture < 7)
                blocks.Write(at, With(block, "moisturized_amount", static_cast<int32_t>(7)));
        } else if (moisture > 0) {
            blocks.Write(at, With(block, "moisturized_amount", static_cast<int32_t>(moisture - 1)));
        } else if (const Growth above = RulesAt(at.Up()).growth;
                   above != Growth::Crop && above != Growth::Stem) {
            blocks.Write(at, Named("minecraft:dirt"));
        }
    }

    void RandomTicks::GrowSapling(const BlockPos& at, uint16_t block) {
        const auto& all = bedrock::Blocks::Get();
        if (!Chance(7))
            return;
        if (!all.Flag(block, "age_bit")) {
            blocks.Write(at, With(block, "age_bit", true));
            return;
        }
        const std::string& name = all.NameOf(block);
        const size_t start = name.find(':') + 1;
        GrowTree(at, name.substr(start, name.rfind("_sapling") - start));
    }

    void RandomTicks::SpreadGrass(const BlockPos& at, uint16_t block) {
        if (!RulesAt(at.Up()).Is(BlockRules::LightPasses)) {
            if (Chance(4))
                blocks.Write(at, Named("minecraft:dirt"));
            return;
        }
        for (int attempt = 0; attempt < 4; attempt++) {
            const int dx = static_cast<int>(rng() % 3) - 1, dy = static_cast<int>(rng() % 5) - 3,
                      dz = static_cast<int>(rng() % 3) - 1;
            const BlockPos target = at.Offset(dx, dy, dz);
            if (RulesAt(target).Is(BlockRules::Dirt) && RulesAt(target.Up()).Is(BlockRules::LightPasses))
                blocks.Write(target, Named(bedrock::Blocks::Get().NameOf(block)));
        }
    }

    void RandomTicks::GrowColumn(const BlockPos& at, uint16_t block) {
        const auto& all = bedrock::Blocks::Get();
        if (!IsAir(at.Up()))
            return;
        int height = 1;
        for (BlockPos below = at.Down(); height < 3; below = below.Down(), height++)
            if (const auto part = blocks.Read(below); !part || !all.SameKind(*part, block))
                break;
        if (height >= 3)
            return;
        if (const int age = State(block, "age"); age < 15) {
            blocks.Write(at, With(block, "age", static_cast<int32_t>(age + 1)));
            return;
        }
        if (table[block].growth == Growth::Cactus)
            for (int face = 2; face < 6; face++)
                if (!IsAir(at.Up().Beside(face)))
                    return;
        blocks.Write(at.Up(), Named(all.NameOf(block)));
        blocks.Write(at, With(block, "age", static_cast<int32_t>(0)));
    }

    // Leaves stay while a log is within 6 steps through other leaves.
    void RandomTicks::DecayLeaves(const BlockPos& at, uint16_t block) {
        if (bedrock::Blocks::Get().Flag(block, "persistent_bit"))
            return;
        std::deque<std::pair<BlockPos, int>> open{{at, 0}};
        std::unordered_set<BlockPos, BlockPosHash> seen{at};
        while (!open.empty() && seen.size() < 1024) {
            const auto [here, steps] = open.front();
            open.pop_front();
            for (int face = 0; face < 6; face++) {
                const BlockPos next = here.Beside(face);
                if (!seen.insert(next).second)
                    continue;
                const BlockRules& there = RulesAt(next);
                if (there.Is(BlockRules::Log) ||
                    !dimensions.Loaded(at.dimension)->Column(next.x >> 4, next.z >> 4))
                    return;
                if (steps + 1 < 6 && there.growth == Growth::Leaves)
                    open.push_back({next, steps + 1});
            }
        }
        if (rules.Value("dotiledrops"))
            drops.Drop(at, block);
        blocks.Write(at, BlockRegistry::kAir);
    }

    void RandomTicks::GrowKelp(const BlockPos& at, uint16_t block) {
        const int age = State(block, "kelp_age");
        if (age < 25 && Chance(7) && RulesAt(at.Up()).fluid == BlockRules::Fluid::Water)
            blocks.Write(at.Up(), With(block, "kelp_age", static_cast<int32_t>(age + 1)));
    }

    void RandomTicks::AgeCopper(const BlockPos& at, uint16_t block) {
        if (!Chance(1200))
            return;
        const auto& entry = bedrock::Blocks::Get().Entry(block);
        if (const std::string next = NextCopperStage(entry.name); !next.empty())
            blocks.Write(at, BlockRegistry::Instance().Intern(next, entry.states));
    }

    void RandomTicks::GrowAmethyst(const BlockPos& at) {
        if (!Chance(5))
            return;
        static constexpr const char* kFaceNames[] = {"down", "up", "north", "south", "west", "east"};
        static constexpr std::string_view kStages[] = {
            "minecraft:small_amethyst_bud", "minecraft:medium_amethyst_bud", "minecraft:large_amethyst_bud",
            "minecraft:amethyst_cluster"};
        const size_t face = rng() % 6;
        const BlockPos spot = at.Beside(static_cast<int>(face));
        const auto there = blocks.Read(spot);
        if (!there)
            return;
        size_t stage = 0;
        if (*there != BlockRegistry::kAir && table[*there].fluid != BlockRules::Fluid::Water) {
            const auto grown = std::ranges::find(kStages, bedrock::Blocks::Get().NameOf(*there));
            stage = static_cast<size_t>(grown - std::begin(kStages)) + 1;
        }
        if (stage < std::size(kStages))
            blocks.Write(spot, BlockRegistry::Instance().Intern(
                                   std::string(kStages[stage]),
                                   {{"minecraft:block_face", std::string(kFaceNames[face])}}));
    }

    bool RandomTicks::GrowTree(const BlockPos& at, std::string wood) {
        const auto& catalog = BlockCatalog::Instance();
        const DimensionRange range = RangeOf(at.dimension);
        if (!catalog.Knows("minecraft:" + wood + "_log") || !catalog.Knows("minecraft:" + wood + "_leaves"))
            wood = "oak";
        const bool spruce = wood == "spruce";
        const bool tall = spruce || wood == "jungle" || wood == "dark_oak" || wood == "pale_oak";
        const int height = (tall ? 6 : wood == "birch" ? 5 : 4) + static_cast<int>(rng() % 3);
        if (at.y + height + 2 > range.MaxY())
            return false;
        for (int dy = 1; dy <= height; dy++)
            if (!RulesAt(at.Up(dy)).Is(BlockRules::TreeRoom))
                return false;
        const BlockRules ground = RulesAt(at.Down());
        if (!ground.Is(BlockRules::TreeGround))
            return false;

        const uint16_t log = BlockRegistry::Instance().Intern("minecraft:" + wood + "_log",
                                                              {{"pillar_axis", std::string("y")}});
        const uint16_t leaves = BlockRegistry::Instance().Intern(
            "minecraft:" + wood + "_leaves", {{"persistent_bit", false}, {"update_bit", false}});
        const auto leaf = [&](int dx, int dy, int dz) {
            if (const BlockPos spot = at.Offset(dx, dy, dz); IsAir(spot))
                blocks.Write(spot, leaves);
        };
        if (spruce) {
            int r = 0;
            for (int dy = height + 1; dy >= 2; dy--) {
                for (int dx = -r; dx <= r; dx++)
                    for (int dz = -r; dz <= r; dz++)
                        if (std::abs(dx) + std::abs(dz) <= r + 1 &&
                            !(std::abs(dx) == r && std::abs(dz) == r && r > 0))
                            leaf(dx, dy, dz);
                r = r >= 2 ? 1 : r + 1;
            }
        } else {
            for (int dy = height - 3; dy <= height + 1; dy++) {
                const int r = dy <= height - 2 ? 2 : 1;
                for (int dx = -r; dx <= r; dx++)
                    for (int dz = -r; dz <= r; dz++) {
                        const bool corner = std::abs(dx) == r && std::abs(dz) == r;
                        if (!corner || (dy != height + 1 && rng() % 2 != 0))
                            leaf(dx, dy, dz);
                    }
            }
        }
        for (int dy = 0; dy < height; dy++)
            blocks.Write(at.Up(dy), log);
        if (ground.Is(BlockRules::TurnsToDirt))
            blocks.Write(at.Down(), Named("minecraft:dirt"));
        return true;
    }
}
