#pragma once

#include "client/systems/renderer/chunk/SectionFaces.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace perlin::gpu {
    // Transpose each column's 15 face pairs at mesh upload. Missing sections
    // have no blocked pairs, including the padding above and below a mesh.
    struct CaveColumn {
        std::array<uint32_t, sectionvis::kPairCount> blocked{};
        unsigned count = 0;
        void Append(uint16_t connections) {
            if (count == 32)
                return;
            const uint32_t bit = 1u << count++;
            if ((connections & sectionvis::kAllConnections) != sectionvis::kAllConnections)
                for (unsigned i = 0; i < blocked.size(); ++i)
                    if (!(connections & (1u << i)))
                        blocked[i] |= bit;
        }
    };
    struct CaveColumnView {
        const CaveColumn* column = nullptr;
        unsigned shift = 0;
        uint32_t Links(int a, int b) const {
            if (a == b)
                return 0;
            if (a > b)
                std::swap(a, b);
            const int pair = sectionvis::PairIndex(a, b);
            return column ? ~(column->blocked[pair] << shift) : ~0u;
        }
    };

    // A path cannot reverse on any axis. All arrivals at a cell therefore
    // have the same forbidden directions, determined by its offset from the
    // camera. Visit columns from the inside out and merge arrivals before
    // reading connectivity. Each horizontal face holds one bit per section.
    class CaveTraversal {
        struct Faces {
            uint32_t west, east, north, south;
        };
        // Propagate arrivals through vertically connected runs. After each
        // step the link mask describes runs twice as long. At most 32 floors.
        template <bool up> static uint32_t Vertical(uint32_t starts, uint32_t links) {
            if (!starts)
                return 0;
            if constexpr (up) {
                uint32_t arrivals = starts << 1;
                for (int n = 1; n < 32; n *= 2) {
                    arrivals |= (arrivals & links) << n;
                    links &= links >> n;
                }
                return arrivals;
            } else {
                uint32_t arrivals = starts >> 1;
                for (int n = 1; n < 32; n *= 2) {
                    arrivals |= (arrivals & links) >> n;
                    links &= links << n;
                }
                return arrivals;
            }
        }
        std::vector<Faces> faces;
        std::vector<uint32_t> reached;

        template <class Visit> static void Outward(int center, int count, Visit visit) {
            visit(center);
            for (int i = center - 1; i >= 0; --i)
                visit(i);
            for (int i = center + 1; i < count; ++i)
                visit(i);
        }

    public:
        // Coordinates are local to the grid. Each callback returns a
        // CaveColumnView aligned to the lowest section of this grid.
        template <class Connectivity>
        std::span<const uint32_t> Walk(int w, int d, int h, int sx, int sz, int ss,
                                       Connectivity&& connectivity) {
            const size_t columns = size_t(w) * d;
            const uint32_t valid = ~0u >> (32 - h);
            const uint32_t above = ~0u << ss;
            const uint32_t below = ~0u >> (31 - ss);
            faces.resize(columns);
            reached.resize(columns);
            const auto column = [w](int x, int z) {
                return size_t(z) * w + x;
            };
            Outward(sz, d, [&](int z) {
                Outward(sx, w, [&](int x) {
                    const size_t col = column(x, z);
                    const uint32_t fromX = x < sx ? faces[col + 1].west : x > sx ? faces[col - 1].east : 0;
                    const uint32_t fromZ = z < sz ? faces[col + w].north : z > sz ? faces[col - w].south : 0;
                    const uint32_t seed = x == sx && z == sz ? (1u << ss) : 0;
                    const uint32_t direct = fromX | fromZ | seed;
                    if (!direct) {
                        faces[col] = {};
                        reached[col] = 0;
                        return;
                    }
                    const auto links = connectivity(col);
                    using sectionvis::Face;
                    const Face entryX = x < sx ? Face::East : Face::West;
                    const Face entryZ = z < sz ? Face::South : Face::North;
                    const auto lateral = [&](Face exit) {
                        return seed | (fromX & links.Links(entryX, exit)) |
                               (fromZ & links.Links(entryZ, exit));
                    };
                    const uint32_t vertical = links.Links(Face::Down, Face::Up);
                    const uint32_t up = Vertical<true>(lateral(Face::Up) & above, vertical) & valid;
                    const uint32_t down = Vertical<false>(lateral(Face::Down) & below, vertical);
                    const auto exits = [&](Face exit) {
                        return lateral(exit) | (up & links.Links(Face::Down, exit)) |
                               (down & links.Links(Face::Up, exit));
                    };
                    faces[col] = {exits(Face::West), exits(Face::East), exits(Face::North),
                                  exits(Face::South)};
                    reached[col] = direct | up | down;
                });
            });
            for (int z = std::max(0, sz - 1); z <= std::min(d - 1, sz + 1); ++z)
                for (int x = std::max(0, sx - 1); x <= std::min(w - 1, sx + 1); ++x)
                    for (int s = std::max(0, ss - 1); s <= std::min(h - 1, ss + 1); ++s)
                        reached[column(x, z)] |= 1u << s;
            return reached;
        }
        size_t ScratchBytes() const noexcept {
            return faces.capacity() * sizeof(Faces) + reached.capacity() * sizeof(uint32_t);
        }
    };
}
