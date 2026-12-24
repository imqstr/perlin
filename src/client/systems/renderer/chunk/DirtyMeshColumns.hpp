#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace perlin {
    template <class Visit> void VisitDirtyNeighbors(int x, int z, Visit&& visit) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int64_t cx = int64_t(x) + dx;
            if (cx < std::numeric_limits<int>::min() || cx > std::numeric_limits<int>::max())
                continue;
            for (int dz = -1; dz <= 1; ++dz) {
                const int64_t cz = int64_t(z) + dz;
                if (cz >= std::numeric_limits<int>::min() && cz <= std::numeric_limits<int>::max())
                    visit(static_cast<int>(cx), static_cast<int>(cz));
            }
        }
    }

    // Dirty columns near the mesh demand boundary fit in a bounded grid.
    // X-major bit rows reproduce the old sorted-unique visitation order.
    class DirtyMeshColumns {
    public:
        bool Reset(int x, int z, int radius) {
            if (radius < 1 || radius > 128)
                return false;
            const int reach = radius + 3;
            firstX = int64_t(x) - reach;
            firstZ = int64_t(z) - reach;
            width = size_t(2 * reach + 1);
            words = (width + 63) / 64;
            bits.assign(width * words, 0);
            activeRows.assign((width + 63) / 64, 0);
            return true;
        }

        void Add(int cx, int cz) {
            const int64_t a = int64_t(cx) - firstX, b = int64_t(cz) - firstZ;
            if (a < 0 || b < 0 || uint64_t(a) >= width || uint64_t(b) >= width)
                return;
            MarkRow(size_t(a));
            bits[size_t(a) * words + size_t(b) / 64] |= uint64_t{1} << (size_t(b) % 64);
        }

        void AddNeighborhood(int x, int z) {
            const int64_t a = int64_t(x) - firstX;
            const int64_t b = int64_t(z) - firstZ;
            // Only the interior can use the three-bit mask without clipping coordinates.
            if (a <= 0 || b <= 0 || a + 1 >= int64_t(width) || b + 1 >= int64_t(width) ||
                x == std::numeric_limits<int>::min() || x == std::numeric_limits<int>::max() ||
                z == std::numeric_limits<int>::min() || z == std::numeric_limits<int>::max()) {
                VisitDirtyNeighbors(x, z, [&](int cx, int cz) {
                    Add(cx, cz);
                });
                return;
            }
            const size_t start = size_t(b - 1);
            const size_t shift = start % 64;
            for (size_t row = size_t(a - 1); row <= size_t(a + 1); ++row) {
                MarkRow(row);
                const size_t word = row * words + start / 64;
                bits[word] |= uint64_t{7} << shift;
                if (shift > 61)
                    bits[word + 1] |= uint64_t{7} >> (64 - shift);
            }
        }

        template <class Visit> void VisitColumns(Visit&& visit) const {
            for (size_t i = 0; i < activeRows.size(); ++i) {
                for (auto rows = activeRows[i]; rows; rows &= rows - 1) {
                    const size_t a = i * 64 + std::countr_zero(rows);
                    for (size_t w = 0; w < words; ++w) {
                        for (auto row = bits[a * words + w]; row; row &= row - 1) {
                            const size_t b = w * 64 + std::countr_zero(row);
                            visit(static_cast<int>(firstX + int64_t(a)),
                                  static_cast<int>(firstZ + int64_t(b)));
                        }
                    }
                }
            }
        }

    private:
        void MarkRow(size_t index) {
            activeRows[index / 64] |= uint64_t{1} << (index % 64);
        }

        std::vector<uint64_t> activeRows;
        std::vector<uint64_t> bits;
        int64_t firstX = 0, firstZ = 0;
        size_t width = 0, words = 0;
    };
}
