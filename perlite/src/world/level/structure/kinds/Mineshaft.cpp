#include "world/level/structure/kinds/Kinds.hpp"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace perlin::server::structure {
    void BuildMineshaft(Start& start) {
        LegacyRandom& r = start.random;
        const int x0 = start.chunkX * 16 + 2, z0 = start.chunkZ * 16 + 2;
        const int y0 = 10 + r.NextInt(30);
        const bool mesa =
            start.world.BiomeIn(x0, y0 + 40, z0, {"badlands", "eroded_badlands", "wooded_badlands"});
        const char* planks = mesa ? "dark_oak_planks" : "oak_planks";
        const char* fence = mesa ? "dark_oak_fence" : "oak_fence";
        // The room the shaft starts from: a dirt-floored cave.
        {
            const int w = 7 + r.NextInt(6), d = 7 + r.NextInt(6), h = 4 + r.NextInt(3);
            Blueprint b("mineshaft_room", w, h, d);
            b.Fill(0, 0, 0, w - 1, 0, d - 1, "dirt");
            b.Fill(0, 1, 0, w - 1, h - 1, d - 1, "air");
            start.Add(std::move(b), 0, x0, y0, z0);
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
            if (start.Clashes(box))
                continue;
            Blueprint b("mineshaft_corridor", sx, 3, sz);
            b.Fill(0, 0, 0, sx - 1, 2, sz - 1, "air");
            for (int i = 0; i < length; i++) {
                const int lx = alongX ? i : 1, lz = alongX ? 1 : i;
                if (r.NextFloat() < 0.7f)
                    b.Set(lx, 0, lz, alongX ? "rail[rail_direction=1]" : "rail");
                if (i % 5 == 2) {
                    // A support: two posts and a beam.
                    const int ax = alongX ? i : 0, az = alongX ? 0 : i, cx = alongX ? i : 2,
                              cz = alongX ? 2 : i;
                    b.Fill(ax, 0, az, ax, 1, az, fence);
                    b.Fill(cx, 0, cz, cx, 1, cz, fence);
                    b.Fill(ax, 2, az, cx, 2, cz, planks);
                    if (r.NextInt(4) == 0)
                        b.Set(alongX ? i : 1, 1, alongX ? 1 : i, "torch[torch_facing_direction=top]");
                }
                for (int w = 0; w < 3; w++)
                    if (r.NextFloat() < 0.05f)
                        b.Set(alongX ? i : w, 2, alongX ? w : i, "web");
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
                b.Set(alongX ? i : 1, 1, alongX ? 1 : i, "mob_spawner");
                const auto across = [&] {
                    return r.NextInt(3);
                };
                const auto along = [&] {
                    return std::clamp(i - 2 + r.NextInt(5), 0, length - 1);
                };
                for (int k = 0; k < 12; k++) {
                    const int lz = alongX ? across() : along(), ly = across(),
                              lx = alongX ? along() : across();
                    b.Set(lx, ly, lz, "web");
                }
            }
            start.Add(std::move(b), 0, bx, t.y, bz);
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
    }
}
