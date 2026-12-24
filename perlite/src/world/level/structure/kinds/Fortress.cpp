#include "world/level/structure/kinds/Kinds.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <utility>
#include <vector>

namespace perlin::server::structure {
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
        constexpr std::string_view fortressNames[] = {
            "fortress_bridge",          "fortress_crossing",
            "fortress_room_crossing",   "fortress_room_stairs",
            "fortress_throne",          "fortress_entrance",
            "fortress_corridor",        "fortress_corridor_crossing",
            "fortress_right_turn",      "fortress_left_turn",
            "fortress_corridor_stairs", "fortress_balcony",
            "fortress_wart_room",       "fortress_end_filler"};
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
        std::shared_ptr<const Blueprint> FortressPiece(int kind, int extra) {
            const auto& s = fortressSpecs[kind];
            auto piece = std::make_shared<Blueprint>(fortressNames[kind], s.w, s.h, s.l);
            Blueprint& b = *piece;
            constexpr auto brick = "nether_brick", air = "air";
            constexpr auto fenceX = "nether_brick_fence";
            constexpr auto fenceZ = "nether_brick_fence";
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
                    b.Fill(x, x + 2, 2, x, x + 2, 5, "nether_brick_stairs[weirdo_direction=0]");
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
                b.Set(3, 5, 5, "mob_spawner");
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
                        b.Fill(1, floor + 1, z, 3, floor + 1, z, "nether_brick_stairs[weirdo_direction=3]");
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
                    b.Set(6, 5, 6, "lava");
                } else {
                    // Stair flight from the lower entrance to the roof-level exit.
                    for (int z = 4; z <= 11; ++z) {
                        const int y = z + 1;
                        b.Fill(5, 5, z, 7, y - 1, z, brick);
                        b.Fill(5, y, z, 7, y, z, "nether_brick_stairs[weirdo_direction=3]");
                        if (y < 12)
                            b.Fill(5, y + 1, z, 7, 13, z, air);
                    }
                    for (int z : {9, 10}) {
                        b.Fill(2, 5, z, 3, 5, z, brick);
                        b.Fill(9, 5, z, 10, 5, z, brick);
                        b.Set(4, 5, z, "nether_brick_stairs[weirdo_direction=1]");
                        b.Set(8, 5, z, "nether_brick_stairs[weirdo_direction=0]");
                        b.Fill(2, 6, z, 10, 7, z, air);
                    }
                    for (int x : {3, 8}) {
                        b.Fill(x, 4, 4, x + 1, 4, 8, "soul_sand");
                        b.Fill(x, 5, 4, x + 1, 5, 8, "nether_wart[age=3]");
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
            return piece;
        }
    }

    void BuildFortress(Start& start) {
        std::map<std::pair<int, int>, std::shared_ptr<const Blueprint>> pieces;
        for (const auto& n : FortressLayout(start.world.seed, start.chunkX, start.chunkZ)) {
            auto& piece = pieces[{n.kind, n.extra}];
            if (!piece) {
                piece = FortressPiece(n.kind, n.extra);
            }
            start.Add(piece, n.direction & 1, n.direction == 1 ? n.box.x1 : n.box.x0, n.box.y0,
                      n.direction == 2 ? n.box.z1 : n.box.z0, n.direction >= 2);
        }
    }
}
