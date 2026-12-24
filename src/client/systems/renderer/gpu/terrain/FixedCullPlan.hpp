#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace perlin::gpu {
    // All layers occupy disjoint ranges in the same per-page vertex arena.
    // Sort the columns once instead of sorting the expanded section records.
    template <class Chunk> struct CullColumn {
        const Chunk* chunk;
        uint32_t page;
        bool lod;
    };

    template <class Map, class Chunk, class Wanted>
    void OrderCullColumns(const Map& chunks, const Map& lods, std::vector<CullColumn<Chunk>>& order,
                          Wanted&& wanted) {
        order.clear();
        if (order.capacity() < chunks.size() + lods.size())
            order.reserve(std::max(chunks.size() + lods.size(), order.capacity() * 2));
        const auto collect = [&](const Map& source, bool lod) {
            for (const auto& entry : source) {
                const auto& g = entry.second;
                if (g.page >= 0 && wanted(static_cast<uint32_t>(g.page)))
                    order.push_back({&g, static_cast<uint32_t>(g.page), lod});
            }
        };
        collect(chunks, false);
        collect(lods, true);
        std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) {
            return a.page != b.page ? a.page < b.page : a.chunk->vOff < b.chunk->vOff;
        });
    }
    template <class Map, class Chunk>
    void OrderCullColumns(const Map& chunks, const Map& lods, std::vector<CullColumn<Chunk>>& order) {
        OrderCullColumns(chunks, lods, order, [](uint32_t) {
            return true;
        });
    }

    // Compare small contiguous blocks. A compact edit needs at most eight
    // copies. Once the limit is reached coalesce subsequent changes.
    struct FixedCullWrites {
        struct Range {
            size_t first, end;
        };
        std::array<Range, 8> ranges{};
        size_t count = 0;
        template <class Record>
        void Plan(const std::vector<Record>& previous, const std::vector<Record>& next, bool full) {
            count = 0;
            if (next.empty())
                return;
            if (full || previous.empty()) {
                ranges[count++] = {0, next.size()};
                return;
            }
            constexpr size_t block = 64;
            for (size_t i = 0; i < next.size(); i += block) {
                const size_t end = std::min(i + block, next.size());
                if (end <= previous.size() &&
                    !std::memcmp(previous.data() + i, next.data() + i, (end - i) * sizeof(Record)))
                    continue;
                if (count && (ranges[count - 1].end == i || count == ranges.size()))
                    ranges[count - 1].end = end;
                else
                    ranges[count++] = {i, end};
            }
        }
    };
}
