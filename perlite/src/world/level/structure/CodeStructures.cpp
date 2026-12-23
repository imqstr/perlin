// Structures the game builds in code rather than from templates, and the small structure features.
// Their layouts follow the game's pieces (sizes, materials, loot tables, where the chests and spawners
// are), drawn here block by block; the exact piece-by-piece randomness of the game's generators is
// not reproduced, so a seed gives the same kind of structure in the same place, laid out differently.
#include "world/level/structure/CodeStructures.hpp"

#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/block/Waterlog.hpp"
#include "world/level/levelgen/GeneratorBiomes.hpp"
#include "world/level/levelgen/bedrock/Random.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <mutex>
#include <numbers>

namespace perlin::server::structure {
    Builder::Builder(std::string name, int sx, int sy, int sz) : t(std::make_shared<Template>()) {
        t->name = std::move(name);
        t->sx = sx;
        t->sy = sy;
        t->sz = sz;
    }

    bool Builder::InBounds(int x, int y, int z) const {
        return x >= 0 && y >= 0 && z >= 0 && x < t->sx && y < t->sy && z < t->sz;
    }

    uint16_t Builder::Index(std::string_view state) {
        const std::string key(state);
        if (const auto it = palette.find(key); it != palette.end())
            return it->second;
        const uint16_t i = static_cast<uint16_t>(t->palette.size());
        JavaState s = ParseState(key);
        const std::string bare = StripNamespace(s.name);
        t->isAir.push_back(bare == "air");
        t->isJigsaw.push_back(false);
        t->isStructureBlock.push_back(false);
        t->palette.push_back(std::move(s));
        palette[key] = i;
        return i;
    }

    void Builder::Set(int x, int y, int z, std::string_view state) {
        if (!InBounds(x, y, z) || state.empty())
            return;
        const uint16_t s = Index(state);
        const auto key = std::make_tuple(x, y, z);
        if (const auto it = at.find(key); it != at.end()) {
            t->blocks[it->second].state = s;
            t->blocks[it->second].nbt = -1;
            return;
        }
        at[key] = t->blocks.size();
        t->blocks.push_back(
            {static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(z), s, -1});
    }

    void Builder::Fill(int x0, int y0, int z0, int x1, int y1, int z1, std::string_view state) {
        for (int x = std::min(x0, x1); x <= std::max(x0, x1); x++)
            for (int y = std::min(y0, y1); y <= std::max(y0, y1); y++)
                for (int z = std::min(z0, z1); z <= std::max(z0, z1); z++)
                    Set(x, y, z, state);
    }

    void Builder::Hollow(int x0, int y0, int z0, int x1, int y1, int z1, std::string_view wall,
                         std::string_view inside) {
        for (int x = x0; x <= x1; x++)
            for (int y = y0; y <= y1; y++)
                for (int z = z0; z <= z1; z++) {
                    const bool edge = x == x0 || x == x1 || y == y0 || y == y1 || z == z0 || z == z1;
                    if (edge)
                        Set(x, y, z, wall);
                    else if (!inside.empty())
                        Set(x, y, z, inside);
                }
    }

    void Builder::Chest(int x, int y, int z, std::string_view facing, std::string_view loot) {
        Set(x, y, z, std::string("minecraft:chest[facing=") + std::string(facing) + "]");
        const auto it = at.find(std::make_tuple(x, y, z));
        if (it == at.end())
            return;
        nbt::Value tag = nbt::Value::Make(nbt::Compound);
        tag.SetString("LootTable", std::string("minecraft:") + std::string(loot));
        t->blocks[it->second].nbt = static_cast<int32_t>(t->nbts.size());
        t->nbts.push_back(std::move(tag));
    }

    void Builder::Spawner(int x, int y, int z, std::string_view mob) {
        Set(x, y, z, "minecraft:spawner");
        (void)mob; // the spawner's mob is not kept by the block yet
    }

    void Builder::Mob(int x, int y, int z, std::string_view id) {
        if (InBounds(x, y, z))
            t->markers.push_back({x, y, z, std::string(id)});
    }

    std::shared_ptr<const Template> Builder::Done() {
        std::ranges::stable_sort(t->blocks, [](const TemplateBlock& a, const TemplateBlock& b) {
            if (a.y != b.y)
                return a.y < b.y;
            if (a.x != b.x)
                return a.x < b.x;
            return a.z < b.z;
        });
        at.clear();
        return t;
    }

    namespace {
        constexpr double kPi = std::numbers::pi;

        void Turned(int turns, int x, int z, int& ox, int& oz) {
            switch (turns & 3) {
            case 1:
                ox = -z, oz = x;
                break;
            case 2:
                ox = -x, oz = -z;
                break;
            case 3:
                ox = z, oz = -x;
                break;
            default:
                ox = x, oz = z;
            }
        }

        void AddPiece(Start& start, std::shared_ptr<const Template> t, int turns, int x, int y, int z) {
            Piece p;
            p.tmpl = std::move(t);
            p.turns = turns;
            p.x = x;
            p.y = y;
            p.z = z;
            int ax, az, bx, bz;
            Turned(turns, 0, 0, ax, az);
            Turned(turns, p.tmpl->sx - 1, p.tmpl->sz - 1, bx, bz);
            p.box = {std::min(ax, bx) + x, y, std::min(az, bz) + z, std::max(ax, bx) + x, y + p.tmpl->sy - 1,
                     std::max(az, bz) + z};
            start.pieces.push_back(std::move(p));
        }

        bool Clashes(const Start& start, const Box& b) {
            for (const Piece& p : start.pieces)
                if (p.box.Intersects(b))
                    return true;
            return false;
        }

        bool BiomeIn(const WorldProbe& probe, int x, int y, int z,
                     std::initializer_list<std::string_view> names) {
            const int b = probe.biome(x, y, z);
            if (b < 0 || b >= static_cast<int>(kGeneratorBiomes.size()))
                return false;
            for (std::string_view n : names)
                if (n == kGeneratorBiomes[b].name)
                    return true;
            return false;
        }

        const char* Pick(LegacyRandom& r, std::initializer_list<const char*> options) {
            const int n = static_cast<int>(options.size());
            return options.begin()[r.NextInt(n)];
        }

        std::string StoneBrick(LegacyRandom& r) {
            const float f = r.NextFloat();
            return f < 0.2f   ? "minecraft:cracked_stone_bricks"
                   : f < 0.5f ? "minecraft:mossy_stone_bricks"
                              : "minecraft:stone_bricks";
        }
    }

    // --- Desert pyramid -------------------------------------------------------------------------
    // Original procedural structures. Deliberately not copies of Mojang's templates.
    bool BuildNativeStructure(std::string_view name, LegacyRandom& r, const WorldProbe& p, int cx, int cz,
                              Start& out) {
        const int x = cx * 16 + 8, z = cz * 16 + 8;
        const auto ground = [&](int a, int b) {
            return p.ground ? p.ground(a, b) : p.surface(a, b);
        };
        const auto place = [&](Builder& b, int bx, int y, int bz) {
            if (y < p.minY || y + b.SizeY() - 1 > p.maxY)
                return;
            AddPiece(out, b.Done(), 0, bx, y, bz);
        };
        if (name.starts_with("village_")) {
            const bool desert = name == "village_desert";
            const std::string wood = name == "village_taiga" || name == "village_snowy" ? "spruce"
                                     : name == "village_savanna"                        ? "acacia"
                                                                                        : "oak";
            const std::string wall = desert ? "minecraft:sandstone" : "minecraft:" + wood + "_planks";
            const std::string roof = desert ? "minecraft:cut_sandstone" : "minecraft:" + wood + "_planks";
            Builder center("perlite:village_well", 7, 5, 7);
            center.Fill(1, 0, 1, 5, 0, 5, "minecraft:cobblestone");
            center.Hollow(1, 1, 1, 5, 3, 5, "minecraft:cobblestone", "");
            center.Fill(2, 2, 2, 4, 3, 4, "minecraft:water");
            center.Fill(1, 3, 1, 5, 3, 5, "minecraft:air");
            center.Mob(0, 1, 0, "minecraft:villager_v2");
            place(center, x - 3, ground(x, z) - 1, z - 3);
            const int houses = 4 + r.NextInt(3);
            for (int i = 0; i < houses; ++i) {
                const int bx = x + (i % 2 ? 10 : -17), bz = z - 17 + (i / 2) * 13;
                const int y = ground(bx + 3, bz + 3) - 1;
                if (std::abs(y - ground(x, z)) > 12)
                    continue;
                Builder house("perlite:village_house", 7, 7, 7);
                house.Hollow(0, 0, 0, 6, 4, 6, wall);
                house.Fill(3, 1, 0, 3, 2, 0, "minecraft:air");
                house.Set(0, 2, 3, "minecraft:glass");
                house.Set(6, 2, 3, "minecraft:glass");
                for (int h = 0; h < 3; ++h)
                    house.Fill(h, 4 + h, 0, 6 - h, 4 + h, 6, roof);
                house.Set(1, 1, 1, "minecraft:crafting_table");
                house.Set(5, 1, 5, "minecraft:torch");
                house.Chest(5, 1, 1, "south", "chests/village/village_plains_house");
                house.Mob(3, 1, 3, "minecraft:villager_v2");
                for (int a = 0; a < 7; ++a)
                    for (int b = 0; b < 7; ++b)
                        house.Support(a, b);
                place(house, bx, y, bz);
            }
        } else if (name == "pillager_outpost") {
            Builder b("perlite:watchtower", 9, 19, 9);
            b.Hollow(1, 0, 1, 7, 17, 7, "minecraft:dark_oak_planks");
            for (int y = 4; y < 17; y += 4) {
                b.Fill(1, y, 1, 7, y, 7, "minecraft:dark_oak_planks");
                b.Set(3, y, 3, "minecraft:air");
            }
            for (int y = 1; y < 17; ++y)
                b.Set(3, y, 3, "minecraft:ladder[facing=north]");
            b.Fill(4, 1, 1, 4, 2, 1, "minecraft:air");
            b.Fill(0, 18, 0, 8, 18, 8, "minecraft:dark_oak_planks");
            b.Chest(5, 17, 5, "south", "chests/pillager_outpost");
            b.Mob(4, 17, 4, "minecraft:pillager");
            place(b, x - 4, ground(x, z) - 1, z - 4);
        } else if (name == "bastion_remnant") {
            const int y = std::clamp(33 + r.NextInt(12), p.minY, p.maxY - 17);
            Builder b("perlite:bastion_hall", 27, 17, 21);
            b.Hollow(0, 0, 0, 26, 15, 20, "minecraft:polished_blackstone_bricks");
            b.Fill(12, 1, 0, 14, 4, 0, "minecraft:air");
            for (int a = 2; a < 26; a += 6)
                for (int q : {2, 18})
                    b.Fill(a, 1, q, a + 1, 14, q + 1, "minecraft:blackstone");
            b.Fill(4, 1, 5, 22, 1, 15, "minecraft:polished_blackstone");
            b.Fill(10, 2, 8, 16, 2, 12, "minecraft:gold_block");
            b.Chest(3, 2, 4, "south", "chests/bastion_treasure");
            b.Chest(23, 2, 16, "north", "chests/bastion_other");
            for (int a : {6, 19})
                b.Mob(a, 2, 8, "minecraft:piglin_brute");
            place(b, x - 13, y, z - 10);
        } else if (name == "igloo") {
            Builder b("perlite:igloo", 7, 5, 7);
            b.Hollow(0, 0, 0, 6, 3, 6, "minecraft:snow_block");
            b.Fill(1, 4, 1, 5, 4, 5, "minecraft:snow_block");
            b.Fill(3, 1, 0, 3, 2, 0, "minecraft:air");
            b.Set(1, 1, 1, "minecraft:crafting_table");
            b.Set(5, 1, 1, "minecraft:furnace[facing=south]");
            place(b, x - 3, ground(x, z) - 1, z - 3);
        } else if (name == "shipwreck") {
            Builder b("perlite:shipwreck", 7, 8, 19);
            b.Hollow(1, 0, 1, 5, 4, 17, "minecraft:oak_planks");
            b.Fill(2, 4, 5, 4, 4, 13, "minecraft:air");
            b.Fill(3, 4, 8, 3, 7, 8, "minecraft:oak_log");
            b.Chest(2, 1, 3, "south", "chests/shipwreck_supply");
            b.Chest(4, 1, 15, "north", "chests/shipwreck_treasure");
            place(b, x - 3, ground(x, z) - 2, z - 9);
        } else if (name == "ocean_ruin") {
            Builder b("perlite:ocean_ruin", 9, 6, 9);
            b.Hollow(0, 0, 0, 8, 4, 8, "minecraft:stone_bricks", "minecraft:water");
            for (int a = 1; a < 8; a += 2)
                b.Fill(a, 3, 0, a, 4, 0, "minecraft:water");
            b.Chest(2, 1, 2, "south", "chests/underwater_ruin_small");
            place(b, x - 4, ground(x, z) - 1, z - 4);
        } else if (name.starts_with("ruined_portal")) {
            Builder b("perlite:ruined_portal", 9, 8, 7);
            b.Fill(0, 0, 0, 8, 0, 6, "minecraft:netherrack");
            b.Fill(2, 1, 3, 2, 5, 3, "minecraft:obsidian");
            b.Fill(6, 1, 3, 6, 4, 3, "minecraft:obsidian");
            b.Fill(2, 1, 3, 6, 1, 3, "minecraft:obsidian");
            b.Set(6, 3, 3, "minecraft:crying_obsidian");
            b.Set(4, 1, 4, "minecraft:gold_block");
            b.Chest(7, 1, 4, "north", "chests/ruined_portal");
            place(b, x - 4, ground(x, z) - 1, z - 3);
        } else if (name == "ancient_city") {
            Builder b("perlite:ancient_city", 29, 10, 29);
            b.Fill(0, 0, 0, 28, 0, 28, "minecraft:deepslate_bricks");
            b.Fill(12, 1, 12, 16, 1, 16, "minecraft:reinforced_deepslate");
            for (int a = 2; a < 28; a += 8)
                for (int q = 2; q < 28; q += 8) {
                    b.Fill(a, 1, q, a + 1, 6, q + 1, "minecraft:deepslate_tiles");
                    b.Set(a, 1, q + 2, "minecraft:sculk");
                }
            b.Chest(3, 1, 3, "south", "chests/ancient_city");
            b.Chest(25, 1, 25, "north", "chests/ancient_city");
            place(b, x - 14, -45, z - 14);
        } else if (name == "trail_ruins") {
            Builder b("perlite:trail_ruins", 9, 11, 9);
            b.Hollow(0, 0, 0, 8, 9, 8, "minecraft:terracotta");
            b.Fill(2, 0, 2, 6, 1, 6, "minecraft:gravel");
            for (int i = 0; i < 5; ++i)
                b.Set(2 + r.NextInt(5), 1, 2 + r.NextInt(5), "minecraft:suspicious_gravel");
            place(b, x - 4, ground(x, z) - 9, z - 4);
        } else if (name == "nether_fossil") {
            Builder b("perlite:nether_fossil", 11, 6, 7);
            b.Fill(1, 1, 3, 9, 1, 3, "minecraft:bone_block[axis=x]");
            for (int a = 1; a < 10; a += 2) {
                b.Fill(a, 1, 1, a, 1, 5, "minecraft:bone_block[axis=z]");
                b.Fill(a, 1, 1, a, 4, 1, "minecraft:bone_block[axis=y]");
                b.Fill(a, 1, 5, a, 4, 5, "minecraft:bone_block[axis=y]");
            }
            place(b, x - 5, ground(x, z), z - 3);
        }
        return !out.pieces.empty();
    }

    bool BuildDesertPyramid(LegacyRandom& r, const WorldProbe& probe, int chunkX, int chunkZ, Start& start) {
        const int x = chunkX * 16, z = chunkZ * 16;
        const int ground = probe.surface(x + 10, z + 10);
        if (!BiomeIn(probe, x + 10, ground, z + 10, {"desert"}))
            return false;
        Builder b("code/desert_pyramid", 21, 27, 21);
        const int g = 12; // ground floor height in the template
        // The game sets the pyramid on the lowest ground under it, up to two blocks lower, on a
        // sandstone base four blocks deep that is propped down to the ground below.
        int lowest = ground;
        for (int dx = 0; dx <= 20; dx += 4)
            for (int dz = 0; dz <= 20; dz += 4)
                lowest = std::min(lowest, probe.surface(x + dx, z + dz));
        lowest = std::min(
            {lowest, probe.surface(x + 20, z), probe.surface(x, z + 20), probe.surface(x + 20, z + 20)});
        const int floorY = lowest - r.NextInt(3);
        b.Fill(0, g - 4, 0, 20, g - 1, 20, "minecraft:sandstone");
        // The hidden chamber, twelve blocks down: four chests and the TNT under the pressure plate.
        b.Fill(7, 0, 7, 13, g - 1, 13, "minecraft:sandstone");
        b.Fill(8, 2, 8, 12, 5, 12, "minecraft:air");
        b.Fill(9, 1, 9, 11, 1, 11, "minecraft:tnt");
        b.Set(10, 2, 10, "minecraft:stone_pressure_plate");
        b.Chest(10, 2, 8, "south", "chests/desert_pyramid");
        b.Chest(10, 2, 12, "north", "chests/desert_pyramid");
        b.Chest(8, 2, 10, "east", "chests/desert_pyramid");
        b.Chest(12, 2, 10, "west", "chests/desert_pyramid");
        for (int y = 2; y <= 5; y++)
            for (const int c : {8, 12})
                b.Set(c, y, c, "minecraft:cut_sandstone");
        b.Fill(10, 6, 10, 10, g - 1, 10, "minecraft:air"); // the shaft under the floor's centre
        // The pyramid: stepped layers, hollow inside.
        for (int k = 0; k <= 9; k++) {
            const int y = g + k;
            b.Fill(k, y, k, 20 - k, y, 20 - k, "minecraft:sandstone");
            if (k < 8 && 20 - k - (k + 1) > 1)
                b.Fill(k + 1, y, k + 1, 19 - k, y, 19 - k, k == 0 ? "minecraft:sandstone" : "minecraft:air");
        }
        b.Fill(1, g, 1, 19, g, 19, "minecraft:sandstone");
        // The floor's pattern: orange terracotta around blue at the centre (over the shaft).
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++)
                if (std::abs(dx) == 2 || std::abs(dz) == 2 || (dx == 0) != (dz == 0))
                    b.Set(10 + dx, g, 10 + dz, "minecraft:orange_terracotta");
        b.Set(10, g, 10, "minecraft:blue_terracotta");
        // The two front towers and the entrance between them.
        for (const int tx : {0, 16}) {
            b.Hollow(tx, g, 0, tx + 4, g + 9, 4, "minecraft:sandstone", "minecraft:air");
            for (int y = g + 2; y <= g + 8; y += 3)
                b.Fill(tx, y, 0, tx + 4, y, 0, "minecraft:orange_terracotta");
            b.Fill(tx + 1, g + 10, 1, tx + 3, g + 10, 3, "minecraft:cut_sandstone");
            b.Fill(tx + 2, g + 1, 4, tx + 2, g + 3, 4, "minecraft:air");
        }
        b.Fill(8, g + 1, 0, 12, g + 4, 0, "minecraft:sandstone");
        b.Fill(9, g + 1, 0, 11, g + 3, 1, "minecraft:air");
        b.Fill(9, g + 5, 0, 11, g + 5, 0, "minecraft:chiseled_sandstone");
        const int turns = r.NextInt(4);
        int ox, oz;
        Turned(turns, 10, 10, ox, oz);
        AddPiece(start, b.Done(), turns, x + 10 - ox, floorY - g, z + 10 - oz);
        // Propped from under the base down (the chamber itself sits inside the ground).
        start.pieces.back().fillDown = "minecraft:sandstone";
        start.pieces.back().fillTop = floorY - 5;
        return true;
    }

    // --- Jungle pyramid -------------------------------------------------------------------------
    bool BuildJunglePyramid(LegacyRandom& r, const WorldProbe& probe, int chunkX, int chunkZ, Start& start) {
        const int x = chunkX * 16, z = chunkZ * 16;
        const int ground = probe.surface(x + 6, z + 7);
        if (!BiomeIn(probe, x + 6, ground, z + 7, {"jungle", "bamboo_jungle"}))
            return false;
        Builder b("code/jungle_pyramid", 12, 14, 15);
        const auto stone = [&] {
            return r.NextFloat() < 0.4f ? "minecraft:mossy_cobblestone" : "minecraft:cobblestone";
        };
        const auto box = [&](int x0, int y0, int z0, int x1, int y1, int z1, bool hollow) {
            for (int xx = x0; xx <= x1; xx++)
                for (int yy = y0; yy <= y1; yy++)
                    for (int zz = z0; zz <= z1; zz++) {
                        const bool edge =
                            xx == x0 || xx == x1 || yy == y0 || yy == y1 || zz == z0 || zz == z1;
                        b.Set(xx, yy, zz, !hollow || edge ? stone() : "minecraft:air");
                    }
        };
        box(0, 0, 0, 11, 4, 14, true);             // the lower floor, half underground
        box(1, 4, 1, 10, 8, 13, true);             // the main hall
        box(2, 8, 2, 9, 11, 12, true);             // the upper storey
        box(3, 11, 4, 8, 13, 10, false);           // the roof
        b.Fill(5, 5, 1, 6, 7, 1, "minecraft:air"); // entrance
        b.Fill(5, 4, 0, 6, 4, 0, "minecraft:cobblestone_stairs[facing=south]");
        for (int y = 1; y <= 3; y++) // stairs down to the lower floor
            b.Fill(5 + 0, y, 10 - y, 6, y, 10 - y, "minecraft:cobblestone_stairs[facing=north]");
        b.Fill(5, 4, 7, 6, 4, 9, "minecraft:air");
        // The arrow trap: tripwire across the lower corridor, a dispenser in the wall.
        b.Set(1, 1, 4, "minecraft:tripwire_hook[facing=east]");
        b.Fill(2, 1, 4, 9, 1, 4, "minecraft:tripwire");
        b.Set(10, 1, 4, "minecraft:tripwire_hook[facing=west]");
        b.Set(10, 2, 6, "minecraft:dispenser[facing=west]");
        b.Chest(2, 1, 12, "east", "chests/jungle_temple");
        // The lever puzzle behind which the second chest waits.
        for (const int lx : {7, 8, 9})
            b.Set(lx, 2, 13, "minecraft:lever[face=wall,facing=north]");
        b.Chest(9, 1, 11, "west", "chests/jungle_temple");
        b.Set(7, 1, 11, "minecraft:sticky_piston[facing=up]");
        const int turns = r.NextInt(4);
        AddPiece(start, b.Done(), turns, x, ground - 4, z);
        return true;
    }

    // --- Swamp hut ------------------------------------------------------------------------------
    bool BuildSwampHut(LegacyRandom& r, const WorldProbe& probe, int chunkX, int chunkZ, Start& start) {
        const int x = chunkX * 16, z = chunkZ * 16;
        const int ground = probe.surface(x + 3, z + 4);
        if (!BiomeIn(probe, x + 3, ground, z + 4, {"swamp"}))
            return false;
        Builder b("code/swamp_hut", 7, 12, 9);
        const int f = 5; // the floor
        for (const int lx : {1, 5})
            for (const int lz : {2, 7})
                b.Fill(lx, 0, lz, lx, f + 3, lz, "minecraft:oak_log");
        b.Fill(1, f, 1, 5, f, 7, "minecraft:spruce_planks");
        b.Fill(1, f + 1, 2, 5, f + 3, 7, "minecraft:spruce_planks");
        b.Fill(2, f + 1, 3, 4, f + 3, 6, "minecraft:air");
        b.Fill(3, f + 1, 2, 3, f + 2, 2, "minecraft:air"); // the door gap
        b.Set(1, f + 2, 4, "minecraft:air");
        b.Set(5, f + 2, 4, "minecraft:air");
        b.Fill(1, f + 1, 1, 5, f + 1, 1, "minecraft:oak_fence");
        b.Fill(0, f + 4, 1, 6, f + 4, 8, "minecraft:spruce_planks");
        b.Fill(0, f + 4, 0, 6, f + 4, 0, "minecraft:spruce_stairs[facing=south]");
        b.Fill(0, f + 4, 8, 6, f + 4, 8, "minecraft:spruce_stairs[facing=north]");
        b.Set(4, f + 1, 6, "minecraft:cauldron");
        b.Set(2, f + 1, 6, "minecraft:crafting_table");
        b.Set(2, f + 2, 3, "minecraft:potted_red_mushroom");
        b.Mob(3, f + 1, 4, "minecraft:witch");
        b.Mob(3, f + 1, 5, "minecraft:cat");
        (void)r;
        AddPiece(start, b.Done(), r.NextInt(4), x, ground - f, z);
        return true;
    }

    // --- Buried treasure ------------------------------------------------------------------------
    bool BuildBuriedTreasure(LegacyRandom& r, const WorldProbe& probe, int chunkX, int chunkZ, Start& start) {
        const int x = chunkX * 16 + 9, z = chunkZ * 16 + 9;
        const int ground = probe.ground ? probe.ground(x, z) : probe.surface(x, z);
        if (!BiomeIn(probe, x, ground, z, {"beach", "snowy_beach"}))
            return false;
        Builder b("code/buried_treasure", 3, 3, 3);
        b.Fill(0, 0, 0, 2, 2, 2, "minecraft:sand");
        b.Chest(1, 1, 1, "north", "chests/buried_treasure");
        (void)r;
        AddPiece(start, b.Done(), 0, x - 1, ground - 4, z - 1);
        return true;
    }

    // --- Mineshaft ------------------------------------------------------------------------------
    bool BuildMineshaft(LegacyRandom& r, const WorldProbe& probe, int chunkX, int chunkZ, Start& start) {
        const int x0 = chunkX * 16 + 2, z0 = chunkZ * 16 + 2;
        const int y0 = 10 + r.NextInt(30);
        const bool mesa = BiomeIn(probe, x0, y0 + 40, z0, {"badlands", "eroded_badlands", "wooded_badlands"});
        const char* planks = mesa ? "minecraft:dark_oak_planks" : "minecraft:oak_planks";
        const char* fence = mesa ? "minecraft:dark_oak_fence" : "minecraft:oak_fence";
        // The room the shaft starts from: a dirt-floored cave.
        {
            const int w = 7 + r.NextInt(6), d = 7 + r.NextInt(6), h = 4 + r.NextInt(3);
            Builder b("code/mineshaft_room", w, h, d);
            b.Fill(0, 0, 0, w - 1, 0, d - 1, "minecraft:dirt");
            b.Fill(0, 1, 0, w - 1, h - 1, d - 1, "minecraft:air");
            AddPiece(start, b.Done(), 0, x0, y0, z0);
        }
        struct Tunnel {
            int x, y, z, dx, dz, depth;
        };
        const Box room = start.pieces.back().box;
        std::vector<Tunnel> todo = {{room.x1 + 1, y0, room.z0 + 2, 1, 0, 0},
                                    {room.x0 - 1, y0, room.z0 + 2, -1, 0, 0},
                                    {room.x0 + 2, y0, room.z1 + 1, 0, 1, 0},
                                    {room.x0 + 2, y0, room.z0 - 1, 0, -1, 0}};
        int made = 0;
        while (!todo.empty() && made < 40) {
            const Tunnel t = todo.back();
            todo.pop_back();
            if (t.depth > 8 || std::abs(t.x - x0) > 80 || std::abs(t.z - z0) > 80)
                continue;
            const int length = 5 * (2 + r.NextInt(4));
            const bool alongX = t.dx != 0;
            const int sx = alongX ? length : 3, sz = alongX ? 3 : length;
            const int bx = t.dx < 0 ? t.x - length + 1 : t.dx > 0 ? t.x : t.x - 1;
            const int bz = t.dz < 0 ? t.z - length + 1 : t.dz > 0 ? t.z : t.z - 1;
            const Box box{bx, t.y, bz, bx + sx - 1, t.y + 2, bz + sz - 1};
            if (Clashes(start, box))
                continue;
            Builder b("code/mineshaft_corridor", sx, 3, sz);
            b.Fill(0, 0, 0, sx - 1, 2, sz - 1, "minecraft:air");
            for (int i = 0; i < length; i++) {
                const int lx = alongX ? i : 1, lz = alongX ? 1 : i;
                if (r.NextFloat() < 0.7f)
                    b.Set(lx, 0, lz,
                          std::string("minecraft:rail[shape=") + (alongX ? "east_west" : "north_south") +
                              "]");
                if (i % 5 == 2) {
                    // A support: two posts and a beam.
                    const int ax = alongX ? i : 0, az = alongX ? 0 : i, cx = alongX ? i : 2,
                              cz = alongX ? 2 : i;
                    b.Fill(ax, 0, az, ax, 1, az, fence);
                    b.Fill(cx, 0, cz, cx, 1, cz, fence);
                    b.Fill(ax, 2, az, cx, 2, cz, planks);
                    if (r.NextInt(4) == 0)
                        b.Set(alongX ? i : 1, 1, alongX ? 1 : i, "minecraft:torch");
                }
                for (int w = 0; w < 3; w++)
                    if (r.NextFloat() < 0.05f)
                        b.Set(alongX ? i : w, 2, alongX ? w : i, "minecraft:cobweb");
            }
            if (r.NextInt(23) == 0) {
                // A chest (the game puts it in a minecart on the rails).
                const int i = 1 + r.NextInt(length - 2);
                b.Chest(alongX ? i : 1, 0, alongX ? 1 : i, alongX ? "north" : "east",
                        "chests/abandoned_mineshaft");
            }
            if (!mesa && r.NextInt(23) == 0) {
                // A cave spider nest.
                const int i = 1 + r.NextInt(length - 2);
                b.Spawner(alongX ? i : 1, 1, alongX ? 1 : i, "minecraft:cave_spider");
                for (int k = 0; k < 12; k++)
                    b.Set(alongX ? std::clamp(i - 2 + r.NextInt(5), 0, length - 1) : r.NextInt(3),
                          r.NextInt(3),
                          alongX ? r.NextInt(3) : std::clamp(i - 2 + r.NextInt(5), 0, length - 1),
                          "minecraft:cobweb");
            }
            AddPiece(start, b.Done(), 0, bx, t.y, bz);
            made++;
            // Onward: straight on, or turning left and right at the end, sometimes a level up or down.
            const int ex = t.x + t.dx * length, ez = t.z + t.dz * length;
            const int ny = std::clamp(t.y + (r.NextInt(5) == 0 ? (r.NextInt(2) ? 4 : -4) : 0), 5, 50);
            if (r.NextInt(3) != 0)
                todo.push_back({ex, ny, ez, t.dx, t.dz, t.depth + 1});
            if (r.NextInt(2) == 0)
                todo.push_back(
                    {ex - t.dx * 2 + t.dz * 2, t.y, ez - t.dz * 2 + t.dx * 2, t.dz, t.dx, t.depth + 1});
            if (r.NextInt(2) == 0)
                todo.push_back(
                    {ex - t.dx * 2 - t.dz * 2, t.y, ez - t.dz * 2 - t.dx * 2, -t.dz, -t.dx, t.depth + 1});
        }
        return true;
    }

    // --- Stronghold ---------------------------------------------------------------------------
    const std::vector<std::pair<int, int>>& StrongholdChunks(int64_t seed) {
        static std::mutex mutex;
        static std::map<int64_t, std::vector<std::pair<int, int>>> cache;
        std::lock_guard lock(mutex);
        auto& out = cache[seed];
        if (!out.empty())
            return out;
        // The game's concentric rings: distance 32, spread 3, count 128.
        LegacyRandom random = LegacyRandom(seed);
        int distance = 32, spread = 3;
        const int count = 128;
        double angle = random.NextDouble() * kPi * 2.0;
        int placed = 0, ring = 0;
        for (int i = 0; i < count; i++) {
            const double d =
                4.0 * distance + distance * ring * 6.0 + (random.NextDouble() - 0.5) * (distance * 2.5);
            out.push_back({static_cast<int>(std::lround(std::cos(angle) * d)),
                           static_cast<int>(std::lround(std::sin(angle) * d))});
            angle += 2.0 * kPi / spread;
            if (++placed == spread) {
                ring++;
                placed = 0;
                spread += 2 * spread / (ring + 1);
                spread = std::min(spread, count - i);
                angle += random.NextDouble() * kPi * 2.0;
            }
        }
        return out;
    }

    namespace {
        // A stronghold room of stone bricks with a doorway on each side it connects to.
        std::shared_ptr<const Template> StrongholdBox(LegacyRandom& r, const char* name, int sx, int sy,
                                                      int sz, const std::function<void(Builder&)>& inside) {
            Builder b(name, sx, sy, sz);
            for (int x = 0; x < sx; x++)
                for (int y = 0; y < sy; y++)
                    for (int z = 0; z < sz; z++) {
                        const bool edge =
                            x == 0 || x == sx - 1 || y == 0 || y == sy - 1 || z == 0 || z == sz - 1;
                        b.Set(x, y, z, edge ? StoneBrick(r) : "minecraft:air");
                    }
            inside(b);
            return b.Done();
        }
    }

    bool BuildStronghold(LegacyRandom& r, const WorldProbe& probe, int chunkX, int chunkZ, Start& start) {
        const int cx = chunkX * 16 + 8, cz = chunkZ * 16 + 8;
        const int y = 10 + r.NextInt(25);
        // Pieces along corridors from a central crossing; one branch ends in the portal room.
        AddPiece(start,
                 StrongholdBox(r, "code/stronghold_crossing", 11, 7, 11,
                               [&](Builder& b) {
                                   for (const auto& [dx, dz] : std::initializer_list<std::pair<int, int>>{
                                            {5, 0}, {5, 10}, {0, 5}, {10, 5}})
                                       b.Fill(dx == 0 || dx == 10 ? dx : 4, 1, dz == 0 || dz == 10 ? dz : 4,
                                              dx == 0 || dx == 10 ? dx : 6, 3, dz == 0 || dz == 10 ? dz : 6,
                                              "minecraft:air");
                                   b.Set(5, 5, 5, "minecraft:torch");
                                   b.Fill(4, 1, 4, 6, 1, 6, "minecraft:stone_brick_slab");
                               }),
                 0, cx - 5, y, cz - 5);
        // The spiral stairs up from the crossing towards the surface.
        {
            Builder b("code/stronghold_stairs", 5, 11, 5);
            for (int yy = 0; yy < 11; yy++)
                for (int x = 0; x < 5; x++)
                    for (int z = 0; z < 5; z++)
                        b.Set(x, yy, z,
                              x == 0 || x == 4 || z == 0 || z == 4 ? StoneBrick(r) : "minecraft:air");
            static const int kSpiral[8][2] = {{1, 1}, {2, 1}, {3, 1}, {3, 2}, {3, 3}, {2, 3}, {1, 3}, {1, 2}};
            for (int yy = 0; yy < 10; yy++) {
                const auto& s = kSpiral[yy % 8];
                b.Set(s[0], yy, s[1], "minecraft:stone_brick_slab");
                b.Set(2, yy, 2, "minecraft:stone_bricks");
            }
            AddPiece(start, b.Done(), 0, cx - 2, y + 6, cz - 2);
        }
        struct Exit {
            int x, z, dx, dz, depth;
        };
        std::vector<Exit> exits = {
            {cx + 6, cz, 1, 0, 0}, {cx - 6, cz, -1, 0, 0}, {cx, cz + 6, 0, 1, 0}, {cx, cz - 6, 0, -1, 0}};
        const int portalBranch = r.NextInt(4);
        bool portal = false;
        int pieces = 0;
        for (size_t branch = 0; branch < exits.size() && pieces < 30; branch++) {
            Exit e = exits[branch];
            const bool toPortal = static_cast<int>(branch) == portalBranch;
            for (int step = 0; step < 4 && pieces < 30; step++) {
                // A corridor.
                const int length = 7 + r.NextInt(9);
                const bool alongX = e.dx != 0;
                const int sx = alongX ? length : 5, sz = alongX ? 5 : length;
                const int bx = e.dx < 0 ? e.x - length + 1 : e.dx > 0 ? e.x : e.x - 2;
                const int bz = e.dz < 0 ? e.z - length + 1 : e.dz > 0 ? e.z : e.z - 2;
                const Box box{bx, y, bz, bx + sx - 1, y + 4, bz + sz - 1};
                if (Clashes(start, box))
                    break;
                const bool chest = r.NextInt(5) == 0;
                AddPiece(
                    start,
                    StrongholdBox(r, "code/stronghold_corridor", sx, 5, sz,
                                  [&](Builder& b) {
                                      if (alongX) {
                                          b.Fill(0, 1, 1, 0, 3, 3, "minecraft:air");
                                          b.Fill(sx - 1, 1, 1, sx - 1, 3, 3, "minecraft:air");
                                      } else {
                                          b.Fill(1, 1, 0, 3, 3, 0, "minecraft:air");
                                          b.Fill(1, 1, sz - 1, 3, 3, sz - 1, "minecraft:air");
                                      }
                                      if (chest)
                                          b.Chest(alongX ? sx / 2 : 1, 1, alongX ? 1 : sz / 2,
                                                  alongX ? "south" : "east", "chests/stronghold_corridor");
                                      b.Set(alongX ? sx / 2 : 2, 3, alongX ? 2 : sz / 2, "minecraft:torch");
                                  }),
                    0, bx, y, bz);
                pieces++;
                e.x += e.dx * length;
                e.z += e.dz * length;
                // A room at the end of it.
                const bool last = step == 3 || (toPortal && step == 1);
                if (toPortal && last && !portal) {
                    // The portal room: lava pool, stairs up to the ring of end portal frames, the
                    // silverfish spawner, iron bars in the windows.
                    const int w = 11, d = 16;
                    const int rx = alongX ? (e.dx > 0 ? e.x : e.x - d + 1) : e.x - w / 2;
                    const int rz = alongX ? e.z - w / 2 : (e.dz > 0 ? e.z : e.z - d + 1);
                    Builder b("code/stronghold_portal_room", alongX ? d : w, 8, alongX ? w : d);
                    const int SX = alongX ? d : w, SZ = alongX ? w : d;
                    for (int xx = 0; xx < SX; xx++)
                        for (int yy = 0; yy < 8; yy++)
                            for (int zz = 0; zz < SZ; zz++) {
                                const bool edge =
                                    xx == 0 || xx == SX - 1 || yy == 0 || yy == 7 || zz == 0 || zz == SZ - 1;
                                b.Set(xx, yy, zz, edge ? StoneBrick(r) : "minecraft:air");
                            }
                    const int mx = SX / 2, mz = SZ / 2;
                    b.Fill(mx - 1, 1, mz - 1, mx + 3, 1, mz + 3, "minecraft:stone_bricks");
                    b.Fill(mx, 1, mz, mx + 2, 1, mz + 2, "minecraft:lava");
                    // The twelve frames around the 3x3 portal, facing in; each has an eye one time in ten.
                    for (int k = 0; k < 3; k++) {
                        const auto frame = [&](int fx, int fz, const char* facing) {
                            b.Set(fx, 2, fz,
                                  std::string("minecraft:end_portal_frame[eye=") +
                                      (r.NextFloat() < 0.1f ? "true" : "false") + ",facing=" + facing + "]");
                        };
                        frame(mx + k, mz - 1, "south");
                        frame(mx + k, mz + 3, "north");
                        frame(mx - 1, mz + k, "east");
                        frame(mx + 3, mz + k, "west");
                    }
                    b.Fill(mx, 2, mz, mx + 2, 2, mz + 2, "minecraft:air");
                    const int sxp = alongX ? (e.dx > 0 ? 2 : SX - 3) : mx + 1,
                              szp = alongX ? mz + 1 : (e.dz > 0 ? 2 : SZ - 3);
                    b.Spawner(sxp, 1, szp, "minecraft:silverfish");
                    if (alongX)
                        b.Fill(e.dx > 0 ? 0 : SX - 1, 1, SZ / 2 - 1, e.dx > 0 ? 0 : SX - 1, 3, SZ / 2 + 1,
                               "minecraft:air");
                    else
                        b.Fill(SX / 2 - 1, 1, e.dz > 0 ? 0 : SZ - 1, SX / 2 + 1, 3, e.dz > 0 ? 0 : SZ - 1,
                               "minecraft:air");
                    for (int yy = 3; yy <= 5; yy++)
                        b.Set(0, yy, SZ / 2, "minecraft:iron_bars");
                    AddPiece(start, b.Done(), 0, rx, y, rz);
                    portal = true;
                    pieces++;
                    break;
                }
                const int kind = r.NextInt(4);
                const int w = kind == 0 ? 14 : 9;
                const int rx = alongX ? (e.dx > 0 ? e.x : e.x - w + 1) : e.x - w / 2;
                const int rz = alongX ? e.z - w / 2 : (e.dz > 0 ? e.z : e.z - w + 1);
                const Box roomBox{rx, y, rz, rx + w - 1, y + (kind == 0 ? 10 : 6), rz + w - 1};
                if (Clashes(start, roomBox))
                    break;
                AddPiece(start,
                         StrongholdBox(r, kind == 0 ? "code/stronghold_library" : "code/stronghold_room", w,
                                       kind == 0 ? 11 : 7, w,
                                       [&](Builder& b) {
                                           const int c = w / 2;
                                           // Doorways on all four sides.
                                           b.Fill(c - 1, 1, 0, c + 1, 3, 0, "minecraft:air");
                                           b.Fill(c - 1, 1, w - 1, c + 1, 3, w - 1, "minecraft:air");
                                           b.Fill(0, 1, c - 1, 0, 3, c + 1, "minecraft:air");
                                           b.Fill(w - 1, 1, c - 1, w - 1, 3, c + 1, "minecraft:air");
                                           if (kind == 0) {
                                               // The library: shelves on the walls, a gallery, two chests.
                                               for (int yy = 1; yy <= 9; yy++)
                                                   for (int i = 1; i < w - 1; i++)
                                                       if (std::abs(i - c) > 1 || yy > 4) {
                                                           b.Set(i, yy, 1, "minecraft:bookshelf");
                                                           b.Set(i, yy, w - 2, "minecraft:bookshelf");
                                                           b.Set(1, yy, i, "minecraft:bookshelf");
                                                           b.Set(w - 2, yy, i, "minecraft:bookshelf");
                                                       }
                                               b.Fill(2, 5, 2, w - 3, 5, w - 3, "minecraft:oak_planks");
                                               b.Fill(3, 5, 3, w - 4, 5, w - 4, "minecraft:air");
                                               b.Fill(2, 6, 2, w - 3, 6, 2, "minecraft:oak_fence");
                                               b.Fill(2, 1, 2, 2, 5, 2, "minecraft:ladder[facing=south]");
                                               b.Chest(3, 1, 3, "south", "chests/stronghold_library");
                                               b.Chest(w - 4, 6, w - 4, "north", "chests/stronghold_library");
                                           } else if (kind == 1) {
                                               // The fountain room.
                                               b.Fill(c - 1, 1, c - 1, c + 1, 1, c + 1,
                                                      "minecraft:stone_bricks");
                                               b.Set(c, 1, c, "minecraft:water");
                                               b.Fill(c, 2, c, c, 5, c, "minecraft:stone_bricks");
                                           } else if (kind == 2) {
                                               // The prison cells.
                                               for (int i = 1; i < w - 1; i++)
                                                   if (i != c)
                                                       b.Fill(i, 1, 3, i, 3, 3, "minecraft:iron_bars");
                                               b.Set(2, 1, 3, "minecraft:iron_door[facing=south,half=lower]");
                                               b.Set(2, 2, 3, "minecraft:iron_door[facing=south,half=upper]");
                                           } else {
                                               // A storeroom with a chest.
                                               b.Chest(2, 1, 2, "south", "chests/stronghold_crossing");
                                               b.Set(c, 5, c, "minecraft:torch");
                                           }
                                       }),
                         0, rx, y, rz);
                pieces++;
                e.x = alongX ? (e.dx > 0 ? rx + w : rx - 1) : rx + w / 2;
                e.z = alongX ? rz + w / 2 : (e.dz > 0 ? rz + w : rz - 1);
                if (r.NextInt(3) == 0) // turn
                    std::swap(e.dx, e.dz);
            }
        }
        if (!portal) {
            // No branch had room: the portal room goes under the crossing.
            Builder b("code/stronghold_portal_room", 11, 8, 11);
            b.Hollow(0, 0, 0, 10, 7, 10, "minecraft:stone_bricks");
            for (int k = 0; k < 3; k++) {
                b.Set(4 + k, 2, 3, "minecraft:end_portal_frame[eye=false,facing=south]");
                b.Set(4 + k, 2, 7, "minecraft:end_portal_frame[eye=false,facing=north]");
                b.Set(3, 2, 4 + k, "minecraft:end_portal_frame[eye=false,facing=east]");
                b.Set(7, 2, 4 + k, "minecraft:end_portal_frame[eye=false,facing=west]");
            }
            b.Fill(4, 1, 4, 6, 1, 6, "minecraft:lava");
            b.Spawner(2, 1, 2, "minecraft:silverfish");
            b.Fill(5, 7, 5, 5, 7, 5, "minecraft:air");
            AddPiece(start, b.Done(), 0, cx - 5, std::max(probe.minY + 2, y - 9), cz - 5);
        }
        return true;
    }

    // --- Nether fortress ----------------------------------------------------------------------
    namespace {
        enum FortressKind {
            Bridge,
            Crossing,
            RoomCrossing,
            RoomStairs,
            Throne,
            Entrance,
            Corridor,
            CorridorCrossing,
            RightTurn,
            LeftTurn,
            CorridorStairs,
            Balcony,
            WartRoom,
            EndFiller
        };
        struct FortressSpec {
            int w, h, l, ox, oy, weight, limit;
            bool repeat;
        };
        constexpr FortressSpec fortressSpecs[] = {
            {5, 10, 19, -1, -3, 30, 0, true},  {19, 10, 19, -8, -3, 10, 4, false},
            {7, 9, 7, -2, 0, 10, 4, false},    {7, 11, 7, -2, 0, 10, 3, false},
            {7, 8, 9, -2, 0, 5, 2, false},     {13, 14, 13, -5, -3, 5, 1, false},
            {5, 7, 5, -1, 0, 25, 0, true},     {5, 7, 5, -1, 0, 15, 5, false},
            {5, 7, 5, -1, 0, 5, 10, false},    {5, 7, 5, -1, 0, 5, 10, false},
            {5, 14, 10, -1, -7, 10, 3, true},  {9, 7, 9, -3, 0, 7, 2, false},
            {13, 14, 13, -5, -3, 5, 2, false}, {5, 10, 8, -1, -3, 0, 0, false}};
        constexpr const char* fortressNames[] = {
            "bridge",          "crossing", "room_crossing",     "room_stairs", "throne",
            "entrance",        "corridor", "corridor_crossing", "right_turn",  "left_turn",
            "corridor_stairs", "balcony",  "wart_room",         "end_filler"};
        struct FortressNode {
            int kind, direction, depth;
            Box box;
            int extra = 0;
        };
        Box FortressBox(int kind, int dir, int x, int y, int z) {
            const auto& s = fortressSpecs[kind];
            y += s.oy;
            switch (dir) {
            case 0:
                return {x + s.ox, y, z, x + s.ox + s.w - 1, y + s.h - 1, z + s.l - 1};
            case 1:
                return {x - s.l + 1, y, z + s.ox, x, y + s.h - 1, z + s.ox + s.w - 1};
            case 2:
                return {x + s.ox, y, z - s.l + 1, x + s.ox + s.w - 1, y + s.h - 1, z};
            default:
                return {x, y, z + s.ox, x + s.l - 1, y + s.h - 1, z + s.ox + s.w - 1};
            }
        }
        // Layout follows the native weighted bridge/castle pools and shared region stream.
        // Directions are south, west, north, east; bounds are inclusive.
        std::vector<FortressNode> FortressLayout(int64_t seed, int cx, int cz) {
            const auto region = [](int v) {
                return v / 30 - (v % 30 < 0);
            };
            bedrock::MersenneTwister rng(
                bedrock::RegionSeed(static_cast<uint32_t>(seed), region(cx), region(cz), 30084232));
            rng.Skip(3); // two candidate offsets, then fortress/bastion selection
            const int x = cx * 16 + 2, z = cz * 16 + 2;
            std::vector<FortressNode> nodes{{Crossing, rng.NextInt(4), 0, {x, 64, z, x + 18, 73, z + 18}}};
            std::vector<size_t> pending;
            std::array<int, 14> used{};
            std::array<std::vector<int>, 2> pools{{{0, 1, 2, 3, 4, 5}, {6, 7, 8, 9, 10, 11, 12}}};
            int last = -1;
            const auto fits = [&](const Box& b) {
                return b.y0 > 10 && std::ranges::none_of(nodes, [&](const auto& p) {
                           return p.box.Intersects(b);
                       });
            };
            const auto add = [&](int px, int py, int pz, int d, int depth, bool castle) {
                auto& pool = pools[castle];
                int total = 0;
                bool hasLimited = false;
                for (int k : pool) {
                    total += fortressSpecs[k].weight;
                    hasLimited |= fortressSpecs[k].limit != 0;
                }
                const bool inRange = std::abs(px - x) <= 112 && std::abs(pz - z) <= 112;
                if (inRange && depth <= 29 && hasLimited) {
                    for (int attempt = 0; attempt < 5; ++attempt) {
                        int roll = rng.NextInt(total);
                        for (auto it = pool.begin(); it != pool.end(); ++it) {
                            const int k = *it;
                            const auto& s = fortressSpecs[k];
                            roll -= s.weight;
                            if (roll >= 0)
                                continue;
                            if (k == last && !s.repeat)
                                break;
                            const auto b = FortressBox(k, d, px, py, pz);
                            if (!fits(b))
                                continue;
                            const int extra = (k == RightTurn || k == LeftTurn) ? (rng.NextInt(3) == 0) : 0;
                            last = k;
                            if (++used[k] == s.limit && s.limit)
                                pool.erase(it);
                            pending.push_back(nodes.size());
                            nodes.push_back({k, d, depth + 1, b, extra});
                            return;
                        }
                    }
                }
                const auto b = FortressBox(EndFiller, d, px, py, pz);
                if (fits(b)) {
                    const int extra = rng.NextInt();
                    pending.push_back(nodes.size());
                    nodes.push_back({EndFiller, d, depth + (inRange ? 1 : 0), b, extra});
                }
            };
            const auto expand = [&](FortressNode n) {
                const Box b = n.box;
                const int d = n.direction;
                const auto forward = [&](int h, int v, bool c) {
                    switch (d) {
                    case 0:
                        add(b.x0 + h, b.y0 + v, b.z1 + 1, 0, n.depth, c);
                        break;
                    case 1:
                        add(b.x0 - 1, b.y0 + v, b.z0 + h, 1, n.depth, c);
                        break;
                    case 2:
                        add(b.x0 + h, b.y0 + v, b.z0 - 1, 2, n.depth, c);
                        break;
                    default:
                        add(b.x1 + 1, b.y0 + v, b.z0 + h, 3, n.depth, c);
                        break;
                    }
                };
                const auto side = [&](int h, int v, bool c, bool positive) {
                    if (d == 0 || d == 2)
                        add(positive ? b.x1 + 1 : b.x0 - 1, b.y0 + v, b.z0 + h, positive ? 3 : 1, n.depth, c);
                    else
                        add(b.x0 + h, b.y0 + v, positive ? b.z1 + 1 : b.z0 - 1, positive ? 0 : 2, n.depth, c);
                };
                switch (n.kind) {
                case Bridge:
                    forward(1, 3, false);
                    break;
                case Crossing:
                    forward(8, 3, false);
                    side(8, 3, false, false);
                    side(8, 3, false, true);
                    break;
                case RoomCrossing:
                    forward(2, 0, false);
                    side(2, 0, false, false);
                    side(2, 0, false, true);
                    break;
                case RoomStairs:
                    side(2, 6, false, true);
                    break;
                case Entrance:
                    forward(5, 3, true);
                    break;
                case Corridor:
                case CorridorStairs:
                    forward(1, 0, true);
                    break;
                case CorridorCrossing:
                    forward(1, 0, true);
                    side(1, 0, true, false);
                    side(1, 0, true, true);
                    break;
                case RightTurn:
                    side(1, 0, true, true);
                    break;
                case LeftTurn:
                    side(1, 0, true, false);
                    break;
                case Balcony: {
                    const int h = (d == 1 || d == 2) ? 5 : 1;
                    side(h, 0, rng.NextInt(8) > 0, false);
                    side(h, 0, rng.NextInt(8) > 0, true);
                    break;
                }
                case WartRoom:
                    forward(5, 3, true);
                    forward(5, 11, true);
                    break;
                default:
                    break;
                }
            };
            expand(nodes.front());
            while (!pending.empty()) {
                const auto i = static_cast<size_t>(rng.NextInt(static_cast<int>(pending.size())));
                const auto n = nodes[pending[i]];
                pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(i));
                expand(n);
            }
            int low = 64, high = 73;
            for (const auto& n : nodes) {
                low = std::min(low, n.box.y0);
                high = std::max(high, n.box.y1);
            }
            const int bound = 70 - (high - low) - 48;
            const int dy = 48 + (bound >= 2 ? rng.NextInt(bound) : 0) - low;
            for (auto& n : nodes) {
                n.box.y0 += dy;
                n.box.y1 += dy;
            }
            return nodes;
        }
        // The bridge geometry is validated against native crossing samples. Other rooms use
        // dimension-correct procedural templates; their internal blocks remain approximate.
        std::shared_ptr<const Template> FortressTemplate(int kind, int extra) {
            const auto& s = fortressSpecs[kind];
            Builder b(std::string("code/fortress_") + fortressNames[kind], s.w, s.h, s.l);
            constexpr auto brick = "minecraft:nether_bricks", air = "minecraft:air";
            constexpr auto fenceX = "minecraft:nether_brick_fence[east=true,west=true]";
            constexpr auto fenceZ = "minecraft:nether_brick_fence[north=true,south=true]";
            auto support = [&](int x0, int z0, int x1, int z1) {
                for (int x = x0; x <= x1; ++x)
                    for (int z = z0; z <= z1; ++z)
                        b.Support(x, z);
            };
            if (kind == Crossing) {
                b.Fill(7, 3, 0, 11, 4, 18, brick);
                b.Fill(0, 3, 7, 18, 4, 11, brick);
                b.Fill(7, 5, 0, 11, 7, 18, air);
                b.Fill(0, 5, 7, 18, 7, 11, air);
                for (int edge : {7, 11}) {
                    b.Fill(edge, 5, 0, edge, 5, 7, brick);
                    b.Fill(edge, 5, 11, edge, 5, 18, brick);
                    b.Fill(0, 5, edge, 6, 5, edge, brick);
                    b.Fill(12, 5, edge, 18, 5, edge, brick);
                }
                for (int lo : {0, 13}) {
                    b.Fill(7, 2, lo, 11, 2, lo + 5, brick);
                    b.Fill(lo, 2, 7, lo + 5, 2, 11, brick);
                }
                for (int lo : {0, 15}) {
                    b.Fill(7, 0, lo, 11, 1, lo + 3, brick);
                    b.Fill(lo, 0, 7, lo + 3, 1, 11, brick);
                }
                support(7, 0, 11, 2);
                support(7, 16, 11, 18);
                support(0, 7, 2, 11);
                support(16, 7, 18, 11);
            } else if (kind == Bridge) {
                b.Fill(0, 3, 0, 4, 4, 18, brick);
                b.Fill(1, 5, 0, 3, 7, 18, air);
                b.Fill(0, 5, 0, 0, 5, 18, brick);
                b.Fill(4, 5, 0, 4, 5, 18, brick);
                for (int lo : {0, 13})
                    b.Fill(0, 2, lo, 4, 2, lo + 5, brick);
                for (int lo : {0, 15})
                    b.Fill(0, 0, lo, 4, 1, lo + 3, brick);
                for (int z : {1, 4, 14, 17})
                    for (int x : {0, 4})
                        b.Fill(x, 1, z, x, 4, z, fenceZ);
                support(0, 0, 4, 2);
                support(0, 16, 4, 18);
            } else if (kind == EndFiller) {
                bedrock::MersenneTwister r(static_cast<uint32_t>(extra));
                for (int x = 0; x < 5; ++x)
                    for (int y : {3, 4})
                        b.Fill(x, y, 0, x, y, r.NextInt(8), brick);
                for (int x : {0, 4})
                    b.Fill(x, 5, 0, x, 5, r.NextInt(8), brick);
                for (int x = 0; x < 5; ++x) {
                    b.Fill(x, 2, 0, x, 2, r.NextInt(5), brick);
                    for (int y = 0; y <= 1; ++y)
                        b.Fill(x, y, 0, x, y, r.NextInt(3), brick);
                }
            } else if (kind == RoomCrossing) {
                b.Fill(0, 0, 0, 6, 1, 6, brick);
                b.Fill(0, 2, 0, 6, 7, 6, air);
                for (int x : {0, 6})
                    for (int z : {0, 6})
                        b.Fill(x, 2, z, x, 6, z, brick);
                for (int i : {0, 6}) {
                    b.Fill(i, 2, 0, i, 6, 1, brick);
                    b.Fill(i, 2, 5, i, 6, 6, brick);
                    b.Fill(0, 2, i, 1, 6, i, brick);
                    b.Fill(5, 2, i, 6, 6, i, brick);
                    b.Fill(i, 6, 2, i, 6, 4, brick);
                    b.Fill(2, 6, i, 4, 6, i, brick);
                    b.Fill(i, 5, 2, i, 5, 4, fenceZ);
                    b.Fill(2, 5, i, 4, 5, i, fenceX);
                }
                support(0, 0, 6, 6);
            } else if (kind == RoomStairs) {
                b.Fill(0, 0, 0, 6, 1, 6, brick);
                b.Fill(0, 2, 0, 6, 10, 6, air);
                b.Fill(0, 2, 0, 1, 8, 6, brick);
                b.Fill(5, 2, 0, 6, 8, 6, brick);
                b.Fill(2, 2, 6, 4, 8, 6, brick);
                for (int x = 1; x <= 5; ++x) {
                    b.Fill(x, 2, 2, x, x + 1, 5, brick);
                    b.Fill(x, x + 2, 2, x, x + 2, 5, "minecraft:nether_brick_stairs[facing=east]");
                }
                b.Fill(6, 6, 2, 6, 9, 4, air);
                support(0, 0, 6, 6);
            } else if (kind == Throne) {
                b.Fill(0, 2, 0, 6, 7, 7, air);
                b.Fill(1, 0, 0, 5, 1, 7, brick);
                b.Fill(1, 2, 1, 5, 2, 7, brick);
                b.Fill(1, 3, 2, 5, 3, 7, brick);
                b.Fill(1, 4, 3, 5, 4, 7, brick);
                for (int x : {1, 5}) {
                    b.Fill(x, 2, 0, x, 4, 2, brick);
                    b.Fill(x, 5, 2, x, 5, 3, brick);
                }
                for (int x : {0, 6}) {
                    b.Fill(x, 5, 3, x, 5, 8, brick);
                    b.Fill(x, 6, 3, x, 6, 8, fenceZ);
                }
                b.Fill(1, 5, 8, 5, 5, 8, brick);
                b.Fill(1, 6, 8, 5, 6, 8, fenceX);
                b.Spawner(3, 5, 5, "minecraft:blaze");
                support(1, 0, 5, 7);
            } else if (kind == CorridorStairs) {
                for (int z = 0; z < 10; ++z) {
                    const int floor = std::max(1, 8 - z);
                    b.Fill(0, 0, z, 4, floor, z, brick);
                    b.Fill(1, floor + 1, z, 3, floor + 4, z, air);
                    b.Fill(0, floor + 1, z, 0, floor + 4, z, brick);
                    b.Fill(4, floor + 1, z, 4, floor + 4, z, brick);
                    b.Fill(0, floor + 5, z, 4, floor + 5, z, brick);
                    if (z <= 7)
                        b.Fill(1, floor + 1, z, 3, floor + 1, z,
                               "minecraft:nether_brick_stairs[facing=north]");
                }
                support(0, 0, 4, 9);
            } else if (kind == Entrance || kind == WartRoom) {
                b.Fill(0, 3, 0, 12, 4, 12, brick);
                b.Fill(0, 5, 0, 12, 13, 12, air);
                // Thick exterior walls and the two-block roof with battlements.
                for (int lo : {0, 11}) {
                    b.Fill(lo, 5, 0, lo + 1, 12, 12, brick);
                    b.Fill(0, 5, lo, 12, 12, lo + 1, brick);
                }
                b.Fill(0, 11, 0, 12, 12, 12, brick);
                b.Fill(5, 5, 0, 7, 8, 1, air);
                b.Fill(5, 5, 11, 7, 8, 12, air);
                for (int i = 1; i < 12; i += 2)
                    for (int a : {0, 12}) {
                        b.Fill(a, 10, i, a, 11, i, fenceZ);
                        b.Fill(i, 10, a, i, 11, a, fenceX);
                    }
                for (int i = 0; i < 13; ++i)
                    for (int a : {0, 12}) {
                        b.Set(a, 13, i, i % 2 == 0 ? fenceZ : brick);
                        b.Set(i, 13, a, i % 2 == 0 ? fenceX : brick);
                    }
                for (int lo : {0, 9}) {
                    b.Fill(lo, 0, 4, lo + 3, 1, 8, brick);
                    b.Fill(4, 0, lo, 8, 1, lo + 3, brick);
                }
                b.Fill(0, 2, 4, 12, 2, 8, brick);
                b.Fill(4, 2, 0, 8, 2, 12, brick);
                if (kind == Entrance) {
                    b.Fill(5, 5, 5, 7, 5, 7, brick);
                    b.Set(6, 5, 6, "minecraft:lava");
                } else {
                    // Stair flight from the lower entrance to the roof-level exit.
                    for (int z = 4; z <= 11; ++z) {
                        const int y = z + 1;
                        b.Fill(5, 5, z, 7, y - 1, z, brick);
                        b.Fill(5, y, z, 7, y, z, "minecraft:nether_brick_stairs[facing=north]");
                        if (y < 12)
                            b.Fill(5, y + 1, z, 7, 13, z, air);
                    }
                    for (int z : {9, 10}) {
                        b.Fill(2, 5, z, 3, 5, z, brick);
                        b.Fill(9, 5, z, 10, 5, z, brick);
                        b.Set(4, 5, z, "minecraft:nether_brick_stairs[facing=west]");
                        b.Set(8, 5, z, "minecraft:nether_brick_stairs[facing=east]");
                        b.Fill(2, 6, z, 10, 7, z, air);
                    }
                    for (int x : {3, 8}) {
                        b.Fill(x, 4, 4, x + 1, 4, 8, "minecraft:soul_sand");
                        b.Fill(x, 5, 4, x + 1, 5, 8, "minecraft:nether_wart[age=3]");
                    }
                    b.Fill(5, 13, 11, 7, 13, 12, air);
                }
                support(4, 0, 8, 2);
                support(4, 10, 8, 12);
                support(0, 4, 2, 8);
                support(10, 4, 12, 8);
            } else if (kind == Balcony) {
                b.Fill(0, 0, 0, 8, 1, 8, brick);
                b.Fill(0, 2, 0, 8, 6, 8, air);
                b.Fill(0, 6, 0, 8, 6, 4, brick);
                b.Fill(0, 2, 0, 0, 5, 4, brick);
                b.Fill(8, 2, 0, 8, 5, 4, brick);
                b.Fill(0, 2, 8, 8, 2, 8, brick);
                b.Fill(0, 3, 8, 8, 3, 8, fenceX);
                b.Fill(0, 2, 1, 0, 4, 3, air);
                b.Fill(8, 2, 1, 8, 4, 3, air);
                b.Fill(0, 2, 5, 0, 4, 7, air);
                b.Fill(8, 2, 5, 8, 4, 7, air);
                support(0, 0, 8, 8);
            } else {
                b.Fill(0, 0, 0, 4, 1, 4, brick);
                b.Fill(0, 2, 0, 4, 5, 4, air);
                b.Fill(0, 6, 0, 4, 6, 4, brick);
                b.Fill(0, 2, 0, 0, 5, 4, brick);
                b.Fill(4, 2, 0, 4, 5, 4, brick);
                for (int x : {0, 4})
                    for (int z : {1, 3})
                        b.Fill(x, 3, z, x, 4, z, fenceZ);
                if (kind == CorridorCrossing) {
                    b.Fill(0, 2, 1, 0, 5, 3, air);
                    b.Fill(4, 2, 1, 4, 5, 3, air);
                }
                if (kind == RightTurn || kind == LeftTurn) {
                    b.Fill(0, 2, 4, 4, 5, 4, brick);
                    for (int x : {1, 3})
                        b.Fill(x, 3, 4, x, 4, 4, fenceX);
                    const int side = kind == RightTurn ? 4 : 0;
                    b.Fill(side, 2, 1, side, 5, 3, air);
                    if (extra)
                        b.Chest(4 - side + (side == 4 ? 1 : -1), 2, 3, "north", "chests/nether_bridge");
                }
                support(0, 0, 4, 4);
            }
            return b.Done();
        }
    }

    bool BuildFortress(LegacyRandom& r, const WorldProbe& probe, int chunkX, int chunkZ, Start& start) {
        (void)r;
        const auto nodes = FortressLayout(probe.seed, chunkX, chunkZ);
        std::map<std::pair<int, int>, std::shared_ptr<const Template>> templates;
        for (const auto& n : nodes) {
            auto key = std::pair{n.kind, n.extra};
            auto& tmpl = templates[key];
            if (!tmpl)
                tmpl = FortressTemplate(n.kind, n.extra);
            Piece p;
            p.tmpl = tmpl;
            p.box = n.box;
            p.y = n.box.y0;
            p.turns = n.direction & 1;
            p.mirrorZ = n.direction >= 2;
            p.x = n.direction == 1 ? n.box.x1 : n.box.x0;
            p.z = n.direction == 2 ? n.box.z1 : n.box.z0;
            start.pieces.push_back(std::move(p));
        }
        return !start.pieces.empty();
    }

    // --- Ocean monument -------------------------------------------------------------------------
    bool BuildMonument(LegacyRandom& r, const WorldProbe& probe, int chunkX, int chunkZ, Start& start) {
        const int x = chunkX * 16 - 29 + 8, z = chunkZ * 16 - 29 + 8;
        if (!BiomeIn(probe, x + 29, 50, z + 29,
                     {"deep_ocean", "deep_cold_ocean", "deep_lukewarm_ocean", "deep_frozen_ocean"}))
            return false;
        Builder b("code/monument", 58, 23, 58);
        const auto prism = [&] {
            const float f = r.NextFloat();
            return f < 0.5f   ? "minecraft:prismarine_bricks"
                   : f < 0.8f ? "minecraft:prismarine"
                              : "minecraft:dark_prismarine";
        };
        // Base slab, outer walls with the two front towers and wings, the roof, water inside.
        b.Fill(0, 0, 0, 57, 22, 57, "minecraft:water");
        for (int xx = 0; xx < 58; xx++)
            for (int zz = 0; zz < 58; zz++)
                b.Set(xx, 0, zz, prism());
        for (int yy = 1; yy <= 12; yy++)
            for (int i = 0; i < 58; i++)
                for (const int w : {0, 57}) {
                    b.Set(i, yy, w, prism());
                    b.Set(w, yy, i, prism());
                }
        b.Fill(23, 1, 0, 34, 9, 0, "minecraft:water"); // the entrance
        for (int k = 0; k < 10; k++)
            b.Fill(k + 1, 13 + k / 2, k + 1, 56 - k, 13 + k / 2, 56 - k, prism());
        b.Fill(10, 13, 10, 47, 17, 47, "minecraft:water");
        // Inner rooms and pillars with sea lanterns.
        for (int px = 8; px < 50; px += 10)
            for (int pz = 8; pz < 50; pz += 10) {
                b.Fill(px, 1, pz, px + 1, 12, pz + 1, prism());
                b.Set(px, 6, pz, "minecraft:sea_lantern");
            }
        b.Fill(24, 1, 24, 33, 8, 33, "minecraft:prismarine_bricks");
        b.Fill(25, 2, 25, 32, 7, 32, "minecraft:water");
        // The treasure: eight gold blocks in the core, wrapped in dark prismarine.
        b.Fill(27, 3, 27, 30, 6, 30, "minecraft:dark_prismarine");
        b.Fill(28, 4, 28, 29, 5, 29, "minecraft:gold_block");
        // Sponge rooms.
        b.Fill(5, 15, 5, 9, 18, 9, "minecraft:wet_sponge");
        b.Fill(6, 16, 6, 8, 17, 8, "minecraft:water");
        // Three elder guardians (the core, both wings) and the guardians.
        b.Mob(28, 9, 28, "minecraft:elder_guardian");
        b.Mob(5, 3, 50, "minecraft:elder_guardian");
        b.Mob(50, 3, 50, "minecraft:elder_guardian");
        for (int i = 0; i < 6; i++)
            b.Mob(10 + r.NextInt(38), 2 + r.NextInt(10), 10 + r.NextInt(38), "minecraft:guardian");
        AddPiece(start, b.Done(), 0, x, 39, z);
        return true;
    }

    // --- End city -------------------------------------------------------------------------------
    bool BuildEndCity(LegacyRandom& r, const WorldProbe& probe, const TemplateStore* store, int chunkX,
                      int chunkZ, Start& start) {
        if (!store)
            return false;
        const int x = chunkX * 16 + 7, z = chunkZ * 16 + 7;
        const int ground = probe.surface(x, z);
        if (ground < 60 || !BiomeIn(probe, x, ground, z, {"end_highlands", "end_midlands"}))
            return false; // only on the outer islands, at least that high
        const int turns = r.NextInt(4);
        int y = ground;
        // The base, its floors, then a tower on top; sometimes a ship floating beside it.
        for (const char* name :
             {"endcity/base_floor", "endcity/second_floor", "endcity/third_floor", "endcity/third_roof"}) {
            const auto t = store->Get(name);
            if (!t)
                return !start.pieces.empty();
            AddPiece(start, t, turns, x, y, z);
            y += t->sy - (std::string_view(name).ends_with("roof") ? 0 : 1);
        }
        if (const auto base = store->Get("endcity/tower_base")) {
            AddPiece(start, base, turns, x + 2, y, z + 2);
            y += base->sy;
            const int floors = 2 + r.NextInt(3);
            for (int i = 0; i < floors; i++)
                if (const auto piece = store->Get("endcity/tower_piece")) {
                    AddPiece(start, piece, turns, x + 2, y, z + 2);
                    y += piece->sy;
                }
            if (const auto top = store->Get("endcity/tower_top"))
                AddPiece(start, top, turns, x + 1, y, z + 1);
        }
        if (r.NextInt(2) == 0)
            if (const auto ship = store->Get("endcity/ship")) {
                const Box box{x + 20,          ground + 10, z - 5, x + 20 + ship->sx, ground + 10 + ship->sy,
                              z - 5 + ship->sz};
                if (!Clashes(start, box))
                    AddPiece(start, ship, 0, x + 20, ground + 10, z - 5);
            }
        return true;
    }

    // --- Woodland mansion ---------------------------------------------------------------------
    bool BuildMansion(LegacyRandom& r, const WorldProbe& probe, const TemplateStore* store, int chunkX,
                      int chunkZ, Start& start) {
        (void)store;
        const int x = chunkX * 16 + 7, z = chunkZ * 16 + 7;
        const int ground = probe.surface(x + 15, z + 15);
        if (!BiomeIn(probe, x + 15, ground, z + 15, {"dark_forest", "pale_garden"}))
            return false;
        // Two storeys of dark oak and cobblestone with rooms off a central hall, a roof, chests,
        // vindicators and evokers.
        const int W = 31, D = 31, H = 18;
        Builder b("code/mansion", W, H, D);
        b.Fill(0, 0, 0, W - 1, 0, D - 1, "minecraft:cobblestone");
        for (int floor = 0; floor < 2; floor++) {
            const int y0 = 1 + floor * 6;
            b.Hollow(0, y0 - 1, 0, W - 1, y0 + 5, D - 1, "minecraft:dark_oak_planks", "minecraft:air");
            for (int i = 0; i < W; i += 5) {
                b.Fill(i, y0, 0, i, y0 + 4, 0, "minecraft:dark_oak_log[axis=y]");
                b.Fill(i, y0, D - 1, i, y0 + 4, D - 1, "minecraft:dark_oak_log[axis=y]");
                b.Fill(0, y0, i, 0, y0 + 4, i, "minecraft:dark_oak_log[axis=y]");
                b.Fill(W - 1, y0, i, W - 1, y0 + 4, i, "minecraft:dark_oak_log[axis=y]");
                if (i + 2 < W) {
                    b.Set(i + 2, y0 + 2, 0, "minecraft:glass_pane[east=true,west=true]");
                    b.Set(i + 2, y0 + 2, D - 1, "minecraft:glass_pane[east=true,west=true]");
                }
            }
            // Rooms: walls every ten blocks with doorways, carpets, a chest in some.
            for (int w = 10; w < W - 1; w += 10) {
                b.Fill(w, y0, 1, w, y0 + 4, D - 2, "minecraft:birch_planks");
                b.Fill(1, y0, w, W - 2, y0 + 4, w, "minecraft:birch_planks");
                for (int k = 5; k < W - 1; k += 10) {
                    b.Fill(w, y0, k, w, y0 + 2, k, "minecraft:air");
                    b.Fill(k, y0, w, k, y0 + 2, w, "minecraft:air");
                }
            }
            for (int rx = 0; rx < 3; rx++)
                for (int rz = 0; rz < 3; rz++) {
                    const int ox = 1 + rx * 10, oz = 1 + rz * 10;
                    const char* carpet =
                        Pick(r, {"minecraft:red_carpet", "minecraft:white_carpet", "minecraft:brown_carpet"});
                    b.Fill(ox + 1, y0, oz + 1, ox + 7, y0, oz + 7, carpet);
                    if (r.NextInt(3) == 0)
                        b.Chest(ox + 1, y0, oz + 1, "south", "chests/woodland_mansion");
                    if (r.NextInt(2) == 0)
                        b.Mob(ox + 4, y0, oz + 4,
                              r.NextInt(3) == 0 ? "minecraft:evocation_illager" : "minecraft:vindicator");
                }
        }
        b.Fill(14, 1, 0, 16, 3, 0, "minecraft:air"); // the front door
        b.Fill(14, 0, 0, 16, 0, 0, "minecraft:cobblestone_stairs[facing=south]");
        for (int k = 0; k < 5; k++)
            b.Fill(k, 13 + k, k, W - 1 - k, 13 + k, D - 1 - k, "minecraft:dark_oak_planks");
        b.Fill(5, 17, 5, W - 6, 17, D - 6, "minecraft:dark_oak_slab[type=bottom]");
        AddPiece(start, b.Done(), r.NextInt(4), x, ground, z);
        return true;
    }

    // --- Chunk features -----------------------------------------------------------------------
    namespace {
        struct ChunkView {
            ChunkColumn& out;
            int minY, maxY;
            uint16_t Get(int x, int y, int z) const {
                if (x < 0 || x > 15 || z < 0 || z > 15 || y < minY || y > maxY)
                    return BlockRegistry::kAir;
                return out.Get(x, y, z);
            }
            void Set(int x, int y, int z, uint16_t b) {
                if (x >= 0 && x <= 15 && z >= 0 && z <= 15 && y > minY && y <= maxY)
                    waterlog::SetGenerated(out, x, y, z, b);
            }
        };
        constexpr std::pair<int, int> kSides4[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        constexpr std::pair<int, int> kCorners4[4] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
        uint16_t Bk(const char* name) {
            return BlockCatalog::Instance().DefaultBlock(name);
        }
        bool Solid(uint16_t b) {
            if (b == BlockRegistry::kAir)
                return false;
            const std::string n = BlockRegistry::Instance().Name(b);
            return !n.contains("water") && !n.contains("lava") && !n.contains("air");
        }
    }

    void PlaceChunkFeatures(int64_t seed, const WorldProbe& probe, const TemplateStore* store, int chunkX,
                            int chunkZ, ChunkColumn& out) {
        if (probe.dimension != kOverworld)
            return;
        LegacyRandom r = LegacyRandom(
            seed ^
            (static_cast<int64_t>(chunkX) * 341873128712ll + static_cast<int64_t>(chunkZ) * 132897987541ll) ^
            0x5DEECE66Dll);
        ChunkView v{out, probe.minY, probe.maxY};
        const uint16_t air = BlockRegistry::kAir, cobble = Bk("minecraft:cobblestone"),
                       mossy = Bk("minecraft:mossy_cobblestone"), spawner = Bk("minecraft:mob_spawner"),
                       chest = Bk("minecraft:chest");
        // Dungeons: rooms of cobblestone with a spawner and up to two chests, where the cave
        // around has between one and five openings at floor level (the game's rule).
        for (int attempt = 0; attempt < 8; attempt++) {
            const int cx = 4 + r.NextInt(8), cz = 4 + r.NextInt(8), cy = probe.minY + 6 + r.NextInt(100);
            const int xr = r.NextInt(2) + 2, zr = r.NextInt(2) + 2;
            int openings = 0;
            bool ok = true;
            for (int dx = -xr - 1; dx <= xr + 1 && ok; dx++)
                for (int dz = -zr - 1; dz <= zr + 1 && ok; dz++)
                    for (int dy = -1; dy <= 4; dy++) {
                        const uint16_t b = v.Get(cx + dx, cy + dy, cz + dz);
                        if ((dy == -1 || dy == 4) && !Solid(b)) {
                            ok = false;
                            break;
                        }
                        if ((std::abs(dx) == xr + 1 || std::abs(dz) == zr + 1) && dy == 0 && b == air &&
                            v.Get(cx + dx, cy + 1, cz + dz) == air)
                            openings++;
                    }
            if (!ok || openings < 1 || openings > 5)
                continue;
            for (int dx = -xr - 1; dx <= xr + 1; dx++)
                for (int dz = -zr - 1; dz <= zr + 1; dz++)
                    for (int dy = 3; dy >= -1; dy--) {
                        const bool wall = std::abs(dx) == xr + 1 || std::abs(dz) == zr + 1 || dy == -1;
                        if (!wall) {
                            v.Set(cx + dx, cy + dy, cz + dz, air);
                        } else if (Solid(v.Get(cx + dx, cy + dy, cz + dz))) {
                            v.Set(cx + dx, cy + dy, cz + dz, dy == -1 && r.NextInt(4) != 0 ? mossy : cobble);
                        }
                    }
            for (int c = 0; c < 2; c++)
                for (int tries = 0; tries < 3; tries++) {
                    const int qx = cx + r.NextInt(xr * 2 + 1) - xr, qz = cz + r.NextInt(zr * 2 + 1) - zr;
                    int walls = 0;
                    for (const auto& d : kSides4)
                        walls += Solid(v.Get(qx + d.first, cy, qz + d.second));
                    if (walls == 1 && v.Get(qx, cy, qz) == air) {
                        v.Set(qx, cy, qz, chest);
                        out.generated.push_back({GeneratedExtra::Loot, chunkX * 16 + qx, cy, chunkZ * 16 + qz,
                                                 "chests/simple_dungeon"});
                        break;
                    }
                }
            v.Set(cx, cy, cz, spawner);
            break;
        }
        // Desert wells: one chunk in a thousand of desert.
        if (r.NextInt(1000) == 0) {
            const int wx = 8, wz = 8;
            const int top = probe.surface(chunkX * 16 + wx, chunkZ * 16 + wz);
            if (BiomeIn(probe, chunkX * 16 + wx, top, chunkZ * 16 + wz, {"desert"})) {
                const uint16_t sandstone = Bk("minecraft:sandstone"), water = Bk("minecraft:water"),
                               slab = Bk("minecraft:sandstone_slab");
                for (int dx = -2; dx <= 2; dx++)
                    for (int dz = -2; dz <= 2; dz++) {
                        v.Set(wx + dx, top - 1, wz + dz, sandstone);
                        v.Set(wx + dx, top - 2, wz + dz, sandstone);
                        if (std::abs(dx) == 2 || std::abs(dz) == 2)
                            v.Set(wx + dx, top, wz + dz, sandstone);
                    }
                v.Set(wx, top - 1, wz, water);
                for (const auto& d : kSides4)
                    v.Set(wx + d.first, top - 1, wz + d.second, water);
                for (const auto& d : kCorners4)
                    for (int h = 0; h < 3; h++)
                        v.Set(wx + d.first, top + h, wz + d.second, sandstone);
                for (int dx = -1; dx <= 1; dx++)
                    for (int dz = -1; dz <= 1; dz++)
                        v.Set(wx + dx, top + 3, wz + dz, dx == 0 && dz == 0 ? sandstone : slab);
            }
        }
        // Fossils: bones in the ground of deserts and swamps, one chunk in 64.
        if (store && r.NextInt(64) == 0) {
            const int fx = chunkX * 16 + 8, fz = chunkZ * 16 + 8;
            const int top = probe.surface(fx, fz);
            if (BiomeIn(probe, fx, top, fz, {"desert", "swamp", "mangrove_swamp"})) {
                const auto& pool = store->Pool("fossils");
                if (!pool.empty())
                    if (const auto t =
                            store->Get(pool[static_cast<size_t>(r.NextInt(static_cast<int>(pool.size())))])) {
                        const int turns = r.NextInt(4), y = top - 15 - r.NextInt(10);
                        const auto& palette = t->Bedrock(turns);
                        for (const TemplateBlock& b : t->blocks) {
                            if (t->isAir[b.state] || palette[b.state] == air || r.NextFloat() > 0.9f)
                                continue;
                            int rx, rz;
                            Turned(turns, b.x, b.z, rx, rz);
                            v.Set(8 - t->sx / 2 + rx, y + b.y, 8 - t->sz / 2 + rz, palette[b.state]);
                        }
                    }
            }
        }
        // Amethyst geodes: one chunk in 24, deep down.
        if (r.NextInt(24) == 0) {
            const int gy = probe.minY + 6 + r.NextInt(80);
            const double radius = 3.5 + r.NextDouble() * 1.5;
            const uint16_t basalt = Bk("minecraft:smooth_basalt"), calcite = Bk("minecraft:calcite"),
                           amethyst = Bk("minecraft:amethyst_block"),
                           budding = Bk("minecraft:budding_amethyst");
            if (Solid(v.Get(8, gy, 8)))
                for (int dx = -6; dx <= 6; dx++)
                    for (int dy = -6; dy <= 6; dy++)
                        for (int dz = -6; dz <= 6; dz++) {
                            const double d = std::sqrt(static_cast<double>(dx * dx + dy * dy + dz * dz));
                            if (d > radius + 2.0)
                                continue;
                            uint16_t b;
                            if (d > radius + 1.0)
                                b = basalt;
                            else if (d > radius)
                                b = calcite;
                            else if (d > radius - 1.0)
                                b = r.NextFloat() < 0.083f ? budding : amethyst;
                            else
                                b = air;
                            v.Set(8 + dx, gy + dy, 8 + dz, b);
                        }
        }
    }
}
