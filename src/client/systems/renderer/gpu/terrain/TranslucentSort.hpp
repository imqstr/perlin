#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <type_traits>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

namespace perlin::gpu {
    class TranslucentNeighborhood {
    public:
        static constexpr int radius = 80;

        template <class Lookup, class Visit>
        void ForEach(float x, float z, uint64_t epoch, size_t count, Lookup lookup, Visit visit) {
            constexpr size_t linearScanThreshold = 2048;
            constexpr float coordinateLimit = 67108864.f;
            // A contiguous scan wins on small worlds. Fall back outside the range where
            // float coordinates can distinguish adjacent chunk centers reliably.
            if (count < linearScanThreshold ||
                !(std::abs(x) < coordinateLimit && std::abs(z) < coordinateLimit)) {
                for (size_t i = 0; i < count; ++i)
                    visit(i);
                return;
            }
            const int cx = static_cast<int>(std::floor(x / static_cast<float>(chunkWidth)));
            const int cz = static_cast<int>(std::floor(z / static_cast<float>(chunkWidth)));
            if (!valid || revision != epoch || cx != centerX || cz != centerZ) {
                size = 0;
                for (int dz = -reach; dz <= reach; ++dz)
                    for (int dx = -reach; dx <= reach; ++dx) {
                        const size_t index = lookup(cx + dx, cz + dz);
                        if (index < count)
                            indices[size++] = index;
                    }
                // Restore the original input order, including ties in the distance sort.
                std::sort(indices.begin(), indices.begin() + size);
                centerX = cx;
                centerZ = cz;
                revision = epoch;
                valid = true;
            }
            for (size_t i = 0; i < size; ++i)
                visit(indices[i]);
        }

    private:
        static constexpr int chunkWidth = 16;
        static constexpr int reach = (radius + chunkWidth - 1) / chunkWidth;
        std::array<size_t, (2 * reach + 1) * (2 * reach + 1)> indices{};
        size_t size = 0;
        uint64_t revision = 0;
        int centerX = 0, centerZ = 0;
        bool valid = false;
    };

    struct QuadSpan {
        uint32_t first = 0, end = 0;
        uint32_t Count() const {
            return end - first;
        }
        explicit operator bool() const {
            return first < end;
        }
        void Include(QuadSpan other) {
            if (!other)
                return;
            if (!*this) {
                *this = other;
                return;
            }
            first = std::min(first, other.first);
            end = std::max(end, other.end);
        }
    };

    // Changed sections can be far apart vertically. Skip large unchanged
    // gaps without creating an unbounded number of driver copy commands.
    struct QuadUploadRanges {
        static constexpr size_t minimumGapBytes = 4096;
        std::array<QuadSpan, 4> ranges{};
        size_t used = 0;
        explicit operator bool() const {
            return used != 0;
        }
        std::span<const QuadSpan> Spans() const {
            return {ranges.data(), used};
        }
        void Include(QuadSpan span, size_t bytesPerQuad) {
            if (!span)
                return;
            if (!used) {
                ranges[used++] = span;
                return;
            }
            // Usually ordered by section. Fold out-of-order or overlapping
            // inputs back into a single safe tail before considering a split.
            while (used > 1 && span.first < ranges[used - 1].first)
                span.Include(ranges[--used]);
            auto& tail = ranges[used - 1];
            if (used < ranges.size() && span.first > tail.end &&
                uint64_t{span.first - tail.end} * bytesPerQuad >= minimumGapBytes)
                ranges[used++] = span;
            else
                tail.Include(span);
        }
    };

    using QuadSortKey = std::pair<float, uint32_t>;

    // Squared distances are nonnegative. Their IEEE bits sort in the
    // same order. Stable byte passes preserve the original index tie break,
    // including after the stable insertion repair below.
    inline void SortQuadDistances(std::span<QuadSortKey> keys) {
        static thread_local std::vector<QuadSortKey> scratch;
        scratch.resize(keys.size());
        auto* from = keys.data();
        auto* to = scratch.data();
        const auto bits = [](float distance) {
            return std::bit_cast<uint32_t>(distance) & 0x7fffffffU;
        };
        std::array<std::array<size_t, 256>, 4> counts{};
        for (const auto& key : keys) {
            const auto value = bits(key.first);
            for (int pass = 0; pass < 4; ++pass)
                ++counts[pass][(value >> (8 * pass)) & 255];
        }
        for (int pass = 0; pass < 4; ++pass) {
            auto& next = counts[pass];
            size_t offset = 0;
            for (int bin = 255; bin >= 0; --bin) {
                const auto n = next[bin];
                next[bin] = offset;
                offset += n;
            }
            for (size_t i = 0; i < keys.size(); ++i) {
                const auto bin = (bits(from[i].first) >> (8 * pass)) & 255;
                to[next[bin]++] = from[i];
            }
            std::swap(from, to);
        }
    }

    // Input keys retain the current draw order as their tie breaker. A
    // permutation cannot move an element across an unchanged prefix/suffix.
    inline QuadSpan SortQuadKeys(std::span<QuadSortKey> keys) {
        const auto before = [](const QuadSortKey& a, const QuadSortKey& b) {
            return a.first > b.first || (a.first == b.first && a.second < b.second);
        };
        size_t firstInversion = 1;
        while (firstInversion < keys.size() && !before(keys[firstInversion], keys[firstInversion - 1]))
            ++firstInversion;
        if (firstInversion >= keys.size())
            return {};

        // Small camera movements usually introduce a handful of inversions.
        // Repair these in place; cap the number of moves so a large camera
        // jump cannot turn this into a quadratic sort. The fallback uses
        // exactly the same distance and original-index comparator.
        constexpr size_t maxRepairMoves = 256;
        constexpr size_t radixSortThreshold = 1024;
        size_t remaining = std::min(keys.size(), maxRepairMoves);
        for (size_t i = firstInversion; i < keys.size(); ++i) {
            if (!before(keys[i], keys[i - 1]))
                continue;
            const auto key = keys[i];
            size_t j = i;
            while (j && before(key, keys[j - 1]) && remaining) {
                keys[j] = keys[j - 1];
                --j;
                --remaining;
            }
            keys[j] = key;
            if (!remaining) {
                if (keys.size() >= radixSortThreshold)
                    SortQuadDistances(keys);
                else
                    std::sort(keys.begin(), keys.end(), before);
                break;
            }
        }
        uint32_t first = 0, end = static_cast<uint32_t>(keys.size());
        while (first < end && keys[first].second == first)
            ++first;
        while (end > first && keys[end - 1].second == end - 1)
            --end;
        return {first, end};
    }

    // A sort can move two pairs hundreds of quads apart within one section.
    // Split large identity gaps while keeping a fixed per-layer copy limit.
    inline void IncludeMovedQuads(QuadUploadRanges& writes, uint32_t offset,
                                  std::span<const QuadSortKey> keys, QuadSpan span, size_t bytesPerQuad) {
        uint32_t first = span.first;
        for (uint32_t i = first; i < span.end;) {
            if (writes.used == writes.ranges.size())
                break;
            if (keys[i].second != i) {
                ++i;
                continue;
            }
            const auto gap = i;
            while (i < span.end && keys[i].second == i)
                ++i;
            if (uint64_t{i - gap} * bytesPerQuad >= QuadUploadRanges::minimumGapBytes) {
                writes.Include({offset + first, offset + gap}, bytesPerQuad);
                first = i;
            }
        }
        writes.Include({offset + first, offset + span.end}, bytesPerQuad);
    }

    // Gather directly into sequential upload memory. Both vertex streams use
    // the same permutation, including ties inherited from previous frames.
    inline void StageQuadOrder(uint8_t* dst, const uint8_t* source, size_t bytes,
                               std::span<const uint32_t> order) {
        for (size_t i = 0; i < order.size();) {
            const size_t start = i++;
            while (i < order.size() && order[i] == order[i - 1] + 1)
                ++i;
            std::memcpy(dst + start * bytes, source + size_t{order[start]} * bytes, (i - start) * bytes);
        }
    }

    // Only the changed span needs scratch space. Unchanged interior entries
    // are left in place; source entries are read from the snapshot.
    template <class T>
    void PermuteQuadSpan(T* base, size_t elementsPerQuad, std::span<const QuadSortKey> keys, QuadSpan span,
                         std::vector<T>& scratch) {
        static_assert(std::is_trivially_copyable_v<T>);
        if (!span)
            return;
        T* first = base + size_t{span.first} * elementsPerQuad;
        scratch.assign(first, base + size_t{span.end} * elementsPerQuad);
        for (uint32_t i = span.first; i < span.end; ++i) {
            const uint32_t from = keys[i].second;
            if (from == i)
                continue;
            std::memcpy(base + size_t{i} * elementsPerQuad,
                        scratch.data() + size_t{from - span.first} * elementsPerQuad,
                        elementsPerQuad * sizeof(T));
        }
    }
}
