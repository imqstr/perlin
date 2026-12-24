#include "world/level/structure/kinds/Kinds.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <string>
#include <utility>

namespace perlin::server::structure {
    std::vector<ChunkPos> StrongholdChunks(int64_t seed) {
        constexpr double pi = std::numbers::pi;
        std::vector<ChunkPos> out;
        LegacyRandom random(seed);
        constexpr int distance = 32, count = 128;
        int spread = 3;
        double angle = random.NextDouble() * pi * 2.0;
        int placed = 0, ring = 0;
        for (int i = 0; i < count; i++) {
            const double d =
                4.0 * distance + distance * ring * 6.0 + (random.NextDouble() - 0.5) * (distance * 2.5);
            out.push_back({static_cast<int>(std::lround(std::cos(angle) * d)),
                           static_cast<int>(std::lround(std::sin(angle) * d))});
            angle += 2.0 * pi / spread;
            if (++placed == spread) {
                ring++;
                placed = 0;
                spread += 2 * spread / (ring + 1);
                spread = std::min(spread, count - i);
                angle += random.NextDouble() * pi * 2.0;
            }
        }
        return out;
    }

    namespace {
        std::string_view StoneBrick(LegacyRandom& r) {
            const float f = r.NextFloat();
            return f < 0.2f ? "cracked_stone_bricks" : f < 0.5f ? "mossy_stone_bricks" : "stone_bricks";
        }

        // A stronghold room of stone bricks with a doorway on each side it connects to.
        Blueprint StrongholdBox(LegacyRandom& r, std::string_view name, int sx, int sy, int sz,
                                const std::function<void(Blueprint&)>& inside) {
            Blueprint b(name, sx, sy, sz);
            for (int x = 0; x < sx; x++)
                for (int y = 0; y < sy; y++)
                    for (int z = 0; z < sz; z++) {
                        const bool edge =
                            x == 0 || x == sx - 1 || y == 0 || y == sy - 1 || z == 0 || z == sz - 1;
                        b.Set(x, y, z, edge ? StoneBrick(r) : "air");
                    }
            inside(b);
            return b;
        }
    }

    void BuildStronghold(Start& start) {
        LegacyRandom& r = start.random;
        const int cx = start.CenterX(), cz = start.CenterZ();
        const int y = 10 + r.NextInt(25);
        // Pieces along corridors from a central crossing; one branch ends in the portal room.
        start.Add(StrongholdBox(r, "stronghold_crossing", 11, 7, 11,
                                [&](Blueprint& b) {
                                    for (const auto& [dx, dz] : std::initializer_list<std::pair<int, int>>{
                                             {5, 0}, {5, 10}, {0, 5}, {10, 5}})
                                        b.Fill(dx == 0 || dx == 10 ? dx : 4, 1, dz == 0 || dz == 10 ? dz : 4,
                                               dx == 0 || dx == 10 ? dx : 6, 3, dz == 0 || dz == 10 ? dz : 6,
                                               "air");
                                    b.Set(5, 5, 5, "torch[torch_facing_direction=top]");
                                    b.Fill(4, 1, 4, 6, 1, 6, "stone_brick_slab");
                                }),
                  0, cx - 5, y, cz - 5);
        // The spiral stairs up from the crossing towards the surface.
        {
            Blueprint b("stronghold_stairs", 5, 11, 5);
            for (int yy = 0; yy < 11; yy++)
                for (int x = 0; x < 5; x++)
                    for (int z = 0; z < 5; z++)
                        b.Set(x, yy, z, x == 0 || x == 4 || z == 0 || z == 4 ? StoneBrick(r) : "air");
            static const int kSpiral[8][2] = {{1, 1}, {2, 1}, {3, 1}, {3, 2}, {3, 3}, {2, 3}, {1, 3}, {1, 2}};
            for (int yy = 0; yy < 10; yy++) {
                const auto& s = kSpiral[yy % 8];
                b.Set(s[0], yy, s[1], "stone_brick_slab");
                b.Set(2, yy, 2, "stone_bricks");
            }
            start.Add(std::move(b), 0, cx - 2, y + 6, cz - 2);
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
                if (start.Clashes(box))
                    break;
                const bool chest = r.NextInt(5) == 0;
                start.Add(StrongholdBox(r, "stronghold_corridor", sx, 5, sz,
                                        [&](Blueprint& b) {
                                            if (alongX) {
                                                b.Fill(0, 1, 1, 0, 3, 3, "air");
                                                b.Fill(sx - 1, 1, 1, sx - 1, 3, 3, "air");
                                            } else {
                                                b.Fill(1, 1, 0, 3, 3, 0, "air");
                                                b.Fill(1, 1, sz - 1, 3, 3, sz - 1, "air");
                                            }
                                            if (chest)
                                                b.Chest(alongX ? sx / 2 : 1, 1, alongX ? 1 : sz / 2,
                                                        alongX ? "south" : "east",
                                                        "chests/stronghold_corridor");
                                            b.Set(alongX ? sx / 2 : 2, 3, alongX ? 2 : sz / 2,
                                                  "torch[torch_facing_direction=top]");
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
                    Blueprint b("stronghold_portal_room", alongX ? d : w, 8, alongX ? w : d);
                    const int SX = alongX ? d : w, SZ = alongX ? w : d;
                    for (int xx = 0; xx < SX; xx++)
                        for (int yy = 0; yy < 8; yy++)
                            for (int zz = 0; zz < SZ; zz++) {
                                const bool edge =
                                    xx == 0 || xx == SX - 1 || yy == 0 || yy == 7 || zz == 0 || zz == SZ - 1;
                                b.Set(xx, yy, zz, edge ? StoneBrick(r) : "air");
                            }
                    const int mx = SX / 2, mz = SZ / 2;
                    b.Fill(mx - 1, 1, mz - 1, mx + 3, 1, mz + 3, "stone_bricks");
                    b.Fill(mx, 1, mz, mx + 2, 1, mz + 2, "lava");
                    // The twelve frames around the 3x3 portal, facing in; each has an eye one time in ten.
                    for (int k = 0; k < 3; k++) {
                        const auto frame = [&](int fx, int fz, const char* facing) {
                            r.NextFloat();
                            b.Set(fx, 2, fz,
                                  "end_portal_frame[minecraft:cardinal_direction=" + std::string(facing) +
                                      "]");
                        };
                        frame(mx + k, mz - 1, "south");
                        frame(mx + k, mz + 3, "north");
                        frame(mx - 1, mz + k, "east");
                        frame(mx + 3, mz + k, "west");
                    }
                    b.Fill(mx, 2, mz, mx + 2, 2, mz + 2, "air");
                    const int sxp = alongX ? (e.dx > 0 ? 2 : SX - 3) : mx + 1,
                              szp = alongX ? mz + 1 : (e.dz > 0 ? 2 : SZ - 3);
                    b.Set(sxp, 1, szp, "mob_spawner");
                    if (alongX)
                        b.Fill(e.dx > 0 ? 0 : SX - 1, 1, SZ / 2 - 1, e.dx > 0 ? 0 : SX - 1, 3, SZ / 2 + 1,
                               "air");
                    else
                        b.Fill(SX / 2 - 1, 1, e.dz > 0 ? 0 : SZ - 1, SX / 2 + 1, 3, e.dz > 0 ? 0 : SZ - 1,
                               "air");
                    for (int yy = 3; yy <= 5; yy++)
                        b.Set(0, yy, SZ / 2, "iron_bars");
                    start.Add(std::move(b), 0, rx, y, rz);
                    portal = true;
                    pieces++;
                    break;
                }
                const int kind = r.NextInt(4);
                const int w = kind == 0 ? 14 : 9;
                const int rx = alongX ? (e.dx > 0 ? e.x : e.x - w + 1) : e.x - w / 2;
                const int rz = alongX ? e.z - w / 2 : (e.dz > 0 ? e.z : e.z - w + 1);
                const Box roomBox{rx, y, rz, rx + w - 1, y + (kind == 0 ? 10 : 6), rz + w - 1};
                if (start.Clashes(roomBox))
                    break;
                start.Add(
                    StrongholdBox(r, kind == 0 ? "stronghold_library" : "stronghold_room", w,
                                  kind == 0 ? 11 : 7, w,
                                  [&](Blueprint& b) {
                                      const int c = w / 2;
                                      // Doorways on all four sides.
                                      b.Fill(c - 1, 1, 0, c + 1, 3, 0, "air");
                                      b.Fill(c - 1, 1, w - 1, c + 1, 3, w - 1, "air");
                                      b.Fill(0, 1, c - 1, 0, 3, c + 1, "air");
                                      b.Fill(w - 1, 1, c - 1, w - 1, 3, c + 1, "air");
                                      if (kind == 0) {
                                          // The library: shelves on the walls, a gallery, two chests.
                                          for (int yy = 1; yy <= 9; yy++)
                                              for (int i = 1; i < w - 1; i++)
                                                  if (std::abs(i - c) > 1 || yy > 4) {
                                                      b.Set(i, yy, 1, "bookshelf");
                                                      b.Set(i, yy, w - 2, "bookshelf");
                                                      b.Set(1, yy, i, "bookshelf");
                                                      b.Set(w - 2, yy, i, "bookshelf");
                                                  }
                                          b.Fill(2, 5, 2, w - 3, 5, w - 3, "oak_planks");
                                          b.Fill(3, 5, 3, w - 4, 5, w - 4, "air");
                                          b.Fill(2, 6, 2, w - 3, 6, 2, "oak_fence");
                                          b.Fill(2, 1, 2, 2, 5, 2, "ladder[facing_direction=3]");
                                          b.Chest(3, 1, 3, "south", "chests/stronghold_library");
                                          b.Chest(w - 4, 6, w - 4, "north", "chests/stronghold_library");
                                      } else if (kind == 1) {
                                          // The fountain room.
                                          b.Fill(c - 1, 1, c - 1, c + 1, 1, c + 1, "stone_bricks");
                                          b.Set(c, 1, c, "water");
                                          b.Fill(c, 2, c, c, 5, c, "stone_bricks");
                                      } else if (kind == 2) {
                                          // The prison cells.
                                          for (int i = 1; i < w - 1; i++)
                                              if (i != c)
                                                  b.Fill(i, 1, 3, i, 3, 3, "iron_bars");
                                          b.Set(2, 1, 3, "iron_door[minecraft:cardinal_direction=west]");
                                          b.Set(2, 2, 3, "iron_door[minecraft:cardinal_direction=west]");
                                      } else {
                                          // A storeroom with a chest.
                                          b.Chest(2, 1, 2, "south", "chests/stronghold_crossing");
                                          b.Set(c, 5, c, "torch[torch_facing_direction=top]");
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
            Blueprint b("stronghold_portal_room", 11, 8, 11);
            b.Hollow(0, 0, 0, 10, 7, 10, "stone_bricks");
            for (int k = 0; k < 3; k++) {
                b.Set(4 + k, 2, 3, "end_portal_frame[minecraft:cardinal_direction=south]");
                b.Set(4 + k, 2, 7, "end_portal_frame[minecraft:cardinal_direction=north]");
                b.Set(3, 2, 4 + k, "end_portal_frame[minecraft:cardinal_direction=east]");
                b.Set(7, 2, 4 + k, "end_portal_frame[minecraft:cardinal_direction=west]");
            }
            b.Fill(4, 1, 4, 6, 1, 6, "lava");
            b.Set(2, 1, 2, "mob_spawner");
            b.Fill(5, 7, 5, 5, 7, 5, "air");
            start.Add(std::move(b), 0, cx - 5, std::max(start.world.minY + 2, y - 9), cz - 5);
        }
    }
}
