#include "world/level/structure/Structures.hpp"

#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Waterlog.hpp"
#include "world/level/levelgen/GeneratorBiomes.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"
#include "world/level/structure/kinds/Kinds.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>

namespace perlin::server::structure {
    namespace {
        int FloorDiv(int a, int b) {
            return a / b - (a % b < 0);
        }

        // The random of a structure that starts in a chunk.
        LegacyRandom LargeFeature(int64_t seed, int chunkX, int chunkZ) {
            LegacyRandom r(seed);
            const int64_t a = r.NextLong(), b = r.NextLong();
            return LegacyRandom(bedrock::WrapMul(chunkX, a) ^ bedrock::WrapMul(chunkZ, b) ^ seed);
        }
        int64_t RegionSeed(int64_t seed, int regionX, int regionZ, int salt) {
            const int64_t region = bedrock::WrapAdd(bedrock::WrapMul(regionX, 341873128712ll),
                                                    bedrock::WrapMul(regionZ, 132897987541ll));
            return bedrock::WrapAdd(bedrock::WrapAdd(region, seed), salt);
        }

        template <VillageStyle Style> void Village(Start& start) {
            BuildVillage(start, Style);
        }
        constexpr StructureKind kVillages[] = {{"village_plains", Village<VillageStyle::Plains>, true},
                                               {"village_desert", Village<VillageStyle::Desert>, true},
                                               {"village_savanna", Village<VillageStyle::Savanna>, true},
                                               {"village_snowy", Village<VillageStyle::Snowy>, true},
                                               {"village_taiga", Village<VillageStyle::Taiga>, true}};
        constexpr StructureKind kOutposts[] = {{"pillager_outpost", BuildPillagerOutpost, true}};
        constexpr StructureKind kAncientCities[] = {{"ancient_city", BuildAncientCity, true}};
        constexpr StructureKind kTrailRuins[] = {{"trail_ruins", BuildTrailRuins}};
        constexpr StructureKind kShipwrecks[] = {{"shipwreck", BuildShipwreck}};
        constexpr StructureKind kOceanRuins[] = {{"ocean_ruin", BuildOceanRuin}};
        constexpr StructureKind kRuinedPortals[] = {{"ruined_portal", BuildRuinedPortal}};
        constexpr StructureKind kBuriedTreasures[] = {{"buried_treasure", BuildBuriedTreasure}};
        constexpr StructureKind kMineshafts[] = {{"mineshaft", BuildMineshaft}};
        constexpr StructureKind kMonuments[] = {{"monument", BuildMonument}};
        constexpr StructureKind kMansions[] = {{"mansion", BuildMansion}};
        constexpr StructureKind kStrongholds[] = {{"stronghold", BuildStronghold}};
        constexpr StructureKind kTemples[] = {{"desert_pyramid", BuildDesertPyramid},
                                              {"jungle_pyramid", BuildJunglePyramid},
                                              {"swamp_hut", BuildSwampHut},
                                              {"igloo", BuildIgloo}};
        constexpr StructureKind kNetherPortals[] = {{"ruined_portal_nether", BuildRuinedPortal}};
        constexpr StructureKind kNetherComplexes[] = {{"bastion_remnant", BuildBastion},
                                                      {"fortress", BuildFortress}};
        constexpr StructureKind kNetherFossils[] = {{"nether_fossil", BuildNetherFossil}};
    }

    // Structures that share a grid: one start in every region of `spacing` chunks, `separation` apart.
    struct StructureGenerator::Set {
        enum class Grid : uint8_t { Even, Triangular, Legacy, NetherComplex, AnyChunk, Rings };
        Grid grid;
        int spacing, separation, salt;
        int reach; // chunks from a start to its farthest piece
        std::span<const StructureKind> kinds;

        std::optional<ChunkPos> StartIn(int64_t seed, int regionX, int regionZ) const {
            const int range = spacing - separation;
            const auto at = [&](int x, int z) {
                return ChunkPos{regionX * spacing + x, regionZ * spacing + z};
            };
            switch (grid) {
            case Grid::NetherComplex: {
                const auto candidate = NetherComplexInRegion(seed, regionX, regionZ);
                return ChunkPos{candidate.chunkX, candidate.chunkZ};
            }
            case Grid::AnyChunk:
                if (LargeFeature(seed, regionX, regionZ).NextDouble() >= static_cast<double>(0.004f)) {
                    return std::nullopt;
                }
                return ChunkPos{regionX, regionZ};
            case Grid::Legacy: {
                LegacyRandom random(RegionSeed(seed, regionX, regionZ, salt));
                const int x = random.NextInt(range), z = random.NextInt(range);
                return at(x, z);
            }
            case Grid::Even:
            case Grid::Triangular: {
                bedrock::MersenneTwister random(
                    static_cast<uint32_t>(RegionSeed(seed, regionX, regionZ, salt)));
                const auto draw = [&] {
                    const int first = random.NextInt(range);
                    return grid == Grid::Even ? first : (first + random.NextInt(range)) / 2;
                };
                const int x = draw(), z = draw();
                return at(x, z);
            }
            case Grid::Rings:
                break;
            }
            return std::nullopt;
        }
    };

    namespace {
        using Set = StructureGenerator::Set;
        using Grid = Set::Grid;
        const Set kVillageSet{Grid::Triangular, 34, 8, 10387312, 1, kVillages};
        const Set kOutpostSet{Grid::Triangular, 80, 24, 165745296, 1, kOutposts};
        // In the order they are written: later sets replace earlier ones.
        const Set kOverworldSets[] = {{Grid::Triangular, 24, 8, 20083232, 1, kAncientCities},
                                      {Grid::Legacy, 34, 8, 83469867, 1, kTrailRuins},
                                      {Grid::Even, 24, 4, 165745295, 1, kShipwrecks},
                                      {Grid::Even, 20, 8, 14357621, 1, kOceanRuins},
                                      {Grid::Even, 40, 15, 40552231, 1, kRuinedPortals},
                                      {Grid::Triangular, 4, 2, 16842397, 0, kBuriedTreasures},
                                      {Grid::AnyChunk, 1, 0, 0, 8, kMineshafts},
                                      {Grid::Triangular, 32, 5, 10387313, 2, kMonuments},
                                      {Grid::Triangular, 80, 20, 10387319, 2, kMansions},
                                      {Grid::Rings, 1, 0, 0, 8, kStrongholds},
                                      {Grid::Even, 32, 8, 14357617, 1, kTemples}};
        const Set kNetherSets[] = {{Grid::Legacy, 40, 15, 34222645, 1, kNetherPortals},
                                   {Grid::NetherComplex, 30, 4, 30084232, 8, kNetherComplexes},
                                   {Grid::Legacy, 2, 1, 14357921, 1, kNetherFossils}};
    }

    NetherComplexCandidate NetherComplexInRegion(int64_t seed, int regionX, int regionZ) {
        bedrock::MersenneTwister random(
            bedrock::RegionSeed(static_cast<uint32_t>(seed), regionX, regionZ, 30084232));
        const int x = random.NextInt(26), z = random.NextInt(26);
        return {regionX * 30 + x, regionZ * 30 + z, random.NextInt(6) < 2};
    }

    bool WorldProbe::BiomeIn(int x, int y, int z, std::initializer_list<std::string_view> names) const {
        const int index = biome(x, y, z);
        return index >= 0 && index < static_cast<int>(kGeneratorBiomes.size()) &&
               std::ranges::find(names, kGeneratorBiomes[static_cast<size_t>(index)].name) != names.end();
    }

    Piece::Piece(std::shared_ptr<const Blueprint> print, int quarterTurns, int px, int py, int pz,
                 bool mirror)
        : blueprint(std::move(print)), blocks(blueprint->Blocks(quarterTurns, mirror)), turns(quarterTurns),
          mirrorZ(mirror), x(px), y(py), z(pz) {
        const auto [ax, az] = WorldXZ(0, 0);
        const auto [bx, bz] = WorldXZ(blueprint->sizeX - 1, blueprint->sizeZ - 1);
        box = {std::min(ax, bx), y, std::min(az, bz), std::max(ax, bx), y + blueprint->sizeY - 1,
               std::max(az, bz)};
    }

    Start::Start(const WorldProbe& probe, int startX, int startZ)
        : world(probe), chunkX(startX), chunkZ(startZ), random(LargeFeature(probe.seed, startX, startZ)) {}

    void Start::Add(Blueprint blueprint, int turns, int x, int y, int z) {
        Add(std::make_shared<const Blueprint>(std::move(blueprint)), turns, x, y, z);
    }

    void Start::Add(std::shared_ptr<const Blueprint> blueprint, int turns, int x, int y, int z,
                    bool mirrorZ) {
        if (y < world.minY || y + blueprint->sizeY - 1 > world.maxY) {
            return;
        }
        pieces.emplace_back(std::move(blueprint), turns, x, y, z, mirrorZ);
        if (pieces.size() == 1) {
            box = pieces.back().box;
        }
        box.Encapsulate(pieces.back().box);
    }

    bool Start::Clashes(const Box& other) const {
        return std::ranges::any_of(pieces, [&](const Piece& piece) {
            return piece.box.Intersects(other);
        });
    }

    bool Start::CenterIn(std::initializer_list<std::string_view> biomes) const {
        const int x = CenterX(), z = CenterZ();
        return world.BiomeIn(x, world.ground(x, z) - 1, z, biomes);
    }

    StructureGenerator::StructureGenerator(WorldProbe worldProbe) : probe(std::move(worldProbe)) {
        if (probe.dimension == kOverworld) {
            sets = {&kVillageSet, &kOutpostSet};
            for (const Set& set : kOverworldSets) {
                sets.push_back(&set);
            }
            strongholds = StrongholdChunks(probe.seed);
        } else {
            for (const Set& set : kNetherSets) {
                sets.push_back(&set);
            }
        }
    }

    StructureGenerator::StartPtr StructureGenerator::Build(const StructureKind& kind, ChunkPos at) const {
        auto start = std::make_shared<Start>(probe, at.x, at.z);
        start->type = kind.type;
        start->levelsGround = kind.levelsGround;
        kind.build(*start);
        return start->pieces.empty() ? nullptr : start;
    }

    StructureGenerator::StartPtr StructureGenerator::Choose(const Set& set, ChunkPos at) const {
        if (set.grid == Grid::NetherComplex) {
            const auto candidate =
                NetherComplexInRegion(probe.seed, FloorDiv(at.x, set.spacing), FloorDiv(at.z, set.spacing));
            return Build(set.kinds[candidate.fortress], at);
        }
        if (&set == &kOutpostSet) {
            constexpr int distance = 10;
            const int spacing = kVillageSet.spacing;
            for (int rx = FloorDiv(at.x - distance, spacing); rx <= FloorDiv(at.x + distance, spacing);
                 ++rx) {
                for (int rz = FloorDiv(at.z - distance, spacing); rz <= FloorDiv(at.z + distance, spacing);
                     ++rz) {
                    const auto village = kVillageSet.StartIn(probe.seed, rx, rz);
                    if (std::abs(village->x - at.x) <= distance && std::abs(village->z - at.z) <= distance) {
                        return nullptr;
                    }
                }
            }
        }
        // Picks among the kinds until one can be built here.
        std::vector<const StructureKind*> kinds;
        for (const StructureKind& kind : set.kinds) {
            kinds.push_back(&kind);
        }
        LegacyRandom random = LargeFeature(probe.seed, at.x, at.z);
        while (!kinds.empty()) {
            const auto chosen =
                kinds.begin() + (kinds.size() > 1 ? random.NextInt(static_cast<int>(kinds.size())) : 0);
            if (auto start = Build(**chosen, at)) {
                return start;
            }
            kinds.erase(chosen);
        }
        return nullptr;
    }

    StructureGenerator::StartPtr StructureGenerator::StartOf(size_t set, ChunkPos at) const {
        constexpr int kMaxSets = 16;
        return *starts.Get(at.x * kMaxSets + static_cast<int>(set), at.z, [&] {
            return Choose(*sets[set], at);
        });
    }

    std::vector<std::shared_ptr<const Start>> StructureGenerator::StartsNear(int chunkX, int chunkZ) const {
        const Box chunk{chunkX * 16, probe.minY, chunkZ * 16, chunkX * 16 + 15, probe.maxY, chunkZ * 16 + 15};
        std::vector<StartPtr> found;
        for (size_t i = 0; i < sets.size(); ++i) {
            const Set& set = *sets[i];
            const auto add = [&](ChunkPos at) {
                if (std::abs(at.x - chunkX) > set.reach || std::abs(at.z - chunkZ) > set.reach) {
                    return;
                }
                if (auto start = StartOf(i, at); start && start->box.Intersects(chunk)) {
                    found.push_back(std::move(start));
                }
            };
            if (set.grid == Grid::Rings) {
                std::ranges::for_each(strongholds, add);
                continue;
            }
            for (int rx = FloorDiv(chunkX - set.reach, set.spacing);
                 rx <= FloorDiv(chunkX + set.reach, set.spacing); ++rx) {
                for (int rz = FloorDiv(chunkZ - set.reach, set.spacing);
                     rz <= FloorDiv(chunkZ + set.reach, set.spacing); ++rz) {
                    if (const auto at = set.StartIn(probe.seed, rx, rz)) {
                        add(*at);
                    }
                }
            }
        }
        return found;
    }

    namespace {
        // The names a structure answers to: its own and the game's names for groups.
        bool TypeMatches(std::string_view type, std::string_view name) {
            if (type == "village") {
                return name.starts_with("village");
            }
            if (type == "temple") {
                return name == "desert_pyramid" || name == "jungle_pyramid" || name == "swamp_hut" ||
                       name == "igloo";
            }
            if (type == "ruins" || type == "ocean_ruins") {
                return name == "ocean_ruin";
            }
            return type == name || (type == "bastion" && name == "bastion_remnant");
        }
    }

    bool StructureGenerator::Locate(const std::string& type, int x, int z, int radius, int& outX,
                                    int& outZ) const {
        const int cx = x >> 4, cz = z >> 4;
        for (size_t i = 0; i < sets.size(); ++i) {
            const Set* set = sets[i];
            if (std::ranges::none_of(set->kinds, [&](const StructureKind& kind) {
                    return TypeMatches(type, kind.type);
                })) {
                continue;
            }
            double best = 1e300;
            if (set->grid == Grid::Rings) {
                for (const ChunkPos& at : strongholds) {
                    if (const double d = std::hypot(at.x - cx, at.z - cz); d < best && d <= radius) {
                        best = d;
                        outX = at.x * 16 + 8;
                        outZ = at.z * 16 + 8;
                    }
                }
            } else {
                for (int rx = FloorDiv(cx - radius, set->spacing); rx <= FloorDiv(cx + radius, set->spacing);
                     ++rx) {
                    for (int rz = FloorDiv(cz - radius, set->spacing);
                         rz <= FloorDiv(cz + radius, set->spacing); ++rz) {
                        const auto at = set->StartIn(probe.seed, rx, rz);
                        const double d = at ? std::hypot(at->x - cx, at->z - cz) : best;
                        if (d >= best) {
                            continue;
                        }
                        const auto start = StartOf(i, *at);
                        if (start && TypeMatches(type, start->type)) {
                            best = d;
                            outX = (start->box.x0 + start->box.x1) / 2;
                            outZ = (start->box.z0 + start->box.z1) / 2;
                        }
                    }
                }
            }
            if (best < 1e300) {
                return true;
            }
        }
        return false;
    }

    namespace {
        bool NameHas(uint16_t block, std::initializer_list<std::string_view> parts) {
            const std::string& name = bedrock::Blocks::Get().NameOf(block);
            return std::ranges::any_of(parts, [&](std::string_view part) {
                return name.contains(part);
            });
        }

        // Writes pieces into one chunk.
        class ChunkWriter {
        public:
            ChunkWriter(const WorldProbe& world, int chunkX, int chunkZ, ChunkColumn& column)
                : probe(world), baseX(chunkX * 16), baseZ(chunkZ * 16), out(column) {}

            Box Chunk() const {
                return {baseX, probe.minY, baseZ, baseX + 15, probe.maxY, baseZ + 15};
            }

            // The ground before any piece stands on it, one above its highest block.
            void MeasureGround() {
                for (int x = 0; x < 16; ++x) {
                    for (int z = 0; z < 16; ++z) {
                        int y = probe.maxY;
                        while (y > probe.minY && out.Get(x, y, z) == BlockRegistry::kAir) {
                            --y;
                        }
                        ground[static_cast<size_t>(x * 16 + z)] = y + 1;
                    }
                }
            }

            void Write(const Piece& piece, bool levelsGround) {
                if (levelsGround) {
                    LevelGround(piece);
                }
                if (piece.sandstoneFrom) {
                    PropOnSandstone(piece);
                }
                PlaceSupports(piece);
                PlaceBlocks(piece);
                PlaceExtras(piece);
            }

        private:
            // Every column of the piece's box inside the chunk, by local x and z.
            template <class Visit> void ForColumns(const Box& box, Visit&& visit) {
                for (int x = std::max(box.x0, baseX); x <= std::min(box.x1, baseX + 15); ++x) {
                    for (int z = std::max(box.z0, baseZ); z <= std::min(box.z1, baseZ + 15); ++z) {
                        visit(x - baseX, z - baseZ);
                    }
                }
            }
            void Set(int x, int y, int z, uint16_t block) {
                waterlog::SetGenerated(out, x, y, z, block);
            }

            // Cuts the ground away above the piece's floor and builds it up below.
            void LevelGround(const Piece& piece) {
                static const uint16_t dirt = BlockCatalog::Instance().DefaultBlock("dirt"),
                                      grass = BlockCatalog::Instance().DefaultBlock("grass_block");
                ForColumns(piece.box, [&](int x, int z) {
                    const int topY = ground[static_cast<size_t>(x * 16 + z)] - 1;
                    const uint16_t top = out.Get(x, topY, z);
                    const uint16_t under = top == grass ? dirt : top;
                    for (int y = piece.box.y0 + 1; y <= std::min(piece.box.y1, probe.maxY); ++y) {
                        const uint16_t here = out.Get(x, y, z);
                        if (here != BlockRegistry::kAir && !NameHas(here, {"water"})) {
                            Set(x, y, z, BlockRegistry::kAir);
                        }
                    }
                    for (int depth = 0; depth < 12; ++depth) {
                        const int y = piece.box.y0 - depth;
                        const uint16_t here = y > probe.minY ? out.Get(x, y, z) : dirt;
                        if (here != BlockRegistry::kAir && !NameHas(here, {"water"})) {
                            break;
                        }
                        Set(x, y, z, depth > 0 ? under : top == dirt ? grass : top);
                    }
                });
            }

            void PropOnSandstone(const Piece& piece) {
                static const uint16_t sandstone = BlockCatalog::Instance().DefaultBlock("sandstone");
                ForColumns(piece.box, [&](int x, int z) {
                    for (int y = *piece.sandstoneFrom; y > probe.minY; --y) {
                        const uint16_t here = out.Get(x, y, z);
                        if (here != BlockRegistry::kAir &&
                            !NameHas(here, {"water", "lava", "short_grass", "tall_grass", "deadbush",
                                            "cactus", "snow_layer", "fern", "bush"})) {
                            break;
                        }
                        Set(x, y, z, sandstone);
                    }
                });
            }

            void PlaceSupports(const Piece& piece) {
                static const uint16_t brick = BlockCatalog::Instance().DefaultBlock("nether_brick");
                for (const auto& [localX, localZ] : piece.blueprint->Supports()) {
                    const auto [wx, wz] = piece.WorldXZ(localX, localZ);
                    const int x = wx - baseX, z = wz - baseZ;
                    if (x < 0 || x > 15 || z < 0 || z > 15) {
                        continue;
                    }
                    for (int y = piece.y - 1; y > probe.minY; --y) {
                        const uint16_t here = out.Get(x, y, z);
                        if (here != BlockRegistry::kAir && !NameHas(here, {"lava"})) {
                            break;
                        }
                        Set(x, y, z, brick);
                    }
                }
            }

            void PlaceBlocks(const Piece& piece) {
                const Blueprint& blueprint = *piece.blueprint;
                ForColumns(piece.box, [&](int x, int z) {
                    const auto [localX, mirroredZ] =
                        Turned(-piece.turns, baseX + x - piece.x, baseZ + z - piece.z);
                    const int localZ = piece.mirrorZ ? -mirroredZ : mirroredZ;
                    for (int y = 0; y < blueprint.sizeY; ++y) {
                        if (const uint8_t state = blueprint.At(localX, y, localZ)) {
                            Set(x, piece.y + y, z, piece.blocks[state - 1]);
                        }
                    }
                });
            }

            void PlaceExtras(const Piece& piece) {
                const auto inChunk = [&](const Blueprint::Extra& extra, auto&& visit) {
                    const auto [wx, wz] = piece.WorldXZ(extra.x, extra.z);
                    if (wx >= baseX && wx <= baseX + 15 && wz >= baseZ && wz <= baseZ + 15) {
                        visit(wx, piece.y + extra.y, wz);
                    }
                };
                for (const auto& chest : piece.blueprint->Chests()) {
                    inChunk(chest, [&](int x, int y, int z) {
                        out.generated.push_back({GeneratedExtra::Loot, x, y, z, std::string(chest.text)});
                    });
                }
                for (const auto& mob : piece.blueprint->Mobs()) {
                    inChunk(mob, [&](int x, int y, int z) {
                        Set(x - baseX, y, z - baseZ, BlockRegistry::kAir);
                        out.generated.push_back({GeneratedExtra::Entity, x, y, z, std::string(mob.text)});
                    });
                }
            }

            const WorldProbe& probe;
            int baseX, baseZ;
            ChunkColumn& out;
            std::array<int, 256> ground{};
        };
    }

    void StructureGenerator::Place(int chunkX, int chunkZ, ChunkColumn& out) const {
        ChunkWriter writer(probe, chunkX, chunkZ, out);
        const Box chunk = writer.Chunk();
        const auto starts = StartsNear(chunkX, chunkZ);
        if (std::ranges::any_of(starts, &Start::levelsGround)) {
            writer.MeasureGround();
        }
        for (const auto& start : starts) {
            for (const Piece& piece : start->pieces) {
                if (piece.box.Intersects(chunk)) {
                    writer.Write(piece, start->levelsGround);
                }
            }
        }
        if (probe.dimension == kOverworld) {
            const int64_t chunkSeed = bedrock::WrapAdd(bedrock::WrapMul(chunkX, 341873128712ll),
                                                       bedrock::WrapMul(chunkZ, 132897987541ll));
            LegacyRandom random(probe.seed ^ chunkSeed ^ 0x5DEECE66Dll);
            PlaceDungeon(random, probe, {chunkX, chunkZ}, out);
            PlaceDesertWell(random, probe, {chunkX, chunkZ}, out);
            PlaceGeode(random, probe, {chunkX, chunkZ}, out);
        }
    }
}
