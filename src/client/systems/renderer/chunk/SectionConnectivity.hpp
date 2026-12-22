#pragma once

#include "client/systems/renderer/chunk/SectionFaces.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace perlin::sectionvis {
    inline constexpr int kSide = 16;
    inline constexpr int kCells = kSide * kSide * kSide;
    using Mask = std::array<uint8_t, kCells>;

    namespace detail {
        inline constexpr int kSides = FaceBit(North) | FaceBit(South) | FaceBit(West) | FaceBit(East);
        inline constexpr int kAllFaces = kSides | FaceBit(Down) | FaceBit(Up);

        struct LookupTables {
            std::array<uint8_t, kCells> faces{};
            std::array<uint16_t, kCells - 14 * 14 * 14> boundary{};
            LookupTables() {
                size_t count = 0;
                for (int i = 0; i < kCells; i++) {
                    const int x = i & 15, z = (i >> 4) & 15, y = i >> 8;
                    faces[i] =
                        static_cast<uint8_t>((y == 0 ? FaceBit(Down) : 0) | (y == 15 ? FaceBit(Up) : 0) |
                                             (z == 0 ? FaceBit(North) : 0) | (z == 15 ? FaceBit(South) : 0) |
                                             (x == 0 ? FaceBit(West) : 0) | (x == 15 ? FaceBit(East) : 0));
                    if (faces[i])
                        boundary[count++] = static_cast<uint16_t>(i);
                }
            }
        };

        inline const LookupTables& Tables() {
            // Construct once with the language's thread-safe local-static initialization. Keeping
            // these larger tables out of constexpr evaluation also fits MSVC's default step limit.
            static const LookupTables tables;
            return tables;
        }

        inline constexpr auto kConnections = [] {
            std::array<uint16_t, 1 << kFaceCount> connections{};
            for (int mask = 0; mask < (1 << kFaceCount); mask++)
                for (int a = 0; a < kFaceCount; a++)
                    if (mask & (1 << a))
                        for (int b = a + 1; b < kFaceCount; b++)
                            if (mask & (1 << b))
                                connections[mask] |= static_cast<uint16_t>(1u << PairIndex(a, b));
            return connections;
        }();

        // Nonzero cells are opaque or already visited. No interior-only component can connect two
        // section faces, so only boundary cells need to start a flood fill.
        inline uint16_t Consume(Mask& seen) {
            // A complete air layer joins all four sides. Only air at the ends
            // reaches the bottom or top, and any solid layer separates those two.
            bool anyAir = false;
            bool anySolid = false;
            for (int y = 0; y < kSide; ++y) {
                const auto* layer = seen.data() + y * 256;
                if (std::memcmp(layer, layer + 1, 255) != 0)
                    break;
                anyAir |= *layer == 0;
                anySolid |= *layer != 0;
                if (y == kSide - 1) {
                    if (!anyAir)
                        return 0;
                    if (!anySolid)
                        return kAllConnections;
                    return kConnections[kSides | (seen.front() == 0 ? FaceBit(Down) : 0)] |
                           kConnections[kSides | (seen.back() == 0 ? FaceBit(Up) : 0)];
                }
            }
            const auto open = std::count(seen.begin(), seen.end(), uint8_t{0});
            // Adjacent faces share 16 edge cells; opposite faces have 256 disjoint
            // straight columns. Fewer than 16 blocked cells cannot disconnect any pair.
            if (open > kCells - kSide)
                return kAllConnections;
            if (!open)
                return 0;

            // A clear cross through one voxel joins all six faces. This is an exact
            // certificate, not a density-based approximation: use the original flood
            // fill if none of these inexpensive probes succeeds.
            if (open >= kCells * 3 / 4) {
                constexpr int centers[][3] = {{8, 8, 8}, {3, 3, 3}, {12, 12, 12}, {3, 12, 8}};
                for (const auto& c : centers) {
                    const int x = c[0], z = c[1], y = c[2];
                    bool clear = true;
                    for (int i = 0; i < kSide; ++i)
                        if (seen[i + 16 * z + 256 * y] || seen[x + 16 * i + 256 * y] ||
                            seen[x + 16 * z + 256 * i]) {
                            clear = false;
                            break;
                        }
                    if (clear)
                        return kAllConnections;
                }
            }

            const auto& tables = Tables();
            std::array<uint16_t, kCells> stack;
            uint16_t connections = 0;
            for (uint16_t start : tables.boundary) {
                if (seen[start])
                    continue;
                unsigned mask = 0;
                size_t count = 0;
                stack[count++] = start;
                seen[start] = 1;
                while (count) {
                    const uint16_t i = stack[--count];
                    const uint8_t faces = tables.faces[i];
                    mask |= faces;
                    if (mask == kAllFaces)
                        return kAllConnections;
                    const auto push = [&](int next) {
                        if (!seen[next]) {
                            seen[next] = 1;
                            stack[count++] = static_cast<uint16_t>(next);
                        }
                    };
                    if (!(faces & FaceBit(West)))
                        push(i - 1);
                    if (!(faces & FaceBit(East)))
                        push(i + 1);
                    if (!(faces & FaceBit(North)))
                        push(i - 16);
                    if (!(faces & FaceBit(South)))
                        push(i + 16);
                    if (!(faces & FaceBit(Down)))
                        push(i - 256);
                    if (!(faces & FaceBit(Up)))
                        push(i + 256);
                }
                connections |= kConnections[mask];
                if (connections == kAllConnections)
                    break;
            }
            return connections;
        }
    }

    // Dense section order is x + 16*z + 256*y. A nonzero byte blocks traversal.
    inline uint16_t Compute(std::span<const uint8_t, kCells> opaque) {
        Mask seen;
        std::memcpy(seen.data(), opaque.data(), seen.size());
        return detail::Consume(seen);
    }

    // ChunkMesher keeps a one-block horizontal border: 18 x 18 cells per Y row. Rows outside the
    // cache's vertical window are air, exactly as BlockCache::Occ treats them.
    inline uint16_t ComputePadded(std::span<const uint8_t> opaque, int yBase, int sectionY) {
        constexpr size_t kRowCells = 18 * 18;
        const size_t rows = opaque.size() / kRowCells;
        Mask seen{};
        for (int y = 0; y < kSide; y++) {
            const int64_t row = static_cast<int64_t>(sectionY) * kSide + y - yBase;
            if (row < 0 || static_cast<uint64_t>(row) >= rows)
                continue;
            const uint8_t* from = opaque.data() + static_cast<size_t>(row) * kRowCells + 18 + 1;
            uint8_t* to = seen.data() + y * 256;
            for (int z = 0; z < kSide; z++)
                std::memcpy(to + z * 16, from + z * 18, kSide);
        }
        return detail::Consume(seen);
    }
}
