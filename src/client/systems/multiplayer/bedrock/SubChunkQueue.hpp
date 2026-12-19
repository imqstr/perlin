#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <functional>
#include <tuple>
#include <vector>

namespace perlin::bedrock {
    // Distance and tie order only depend on the column. Keep one heap entry
    // per column and the Y coordinates in descending order for O(1) removal.
    class SubChunkQueue {
    public:
        using Key = std::tuple<int, int, int, int>;
        SubChunkQueue() = default;
        SubChunkQueue(const SubChunkQueue&) = delete;
        SubChunkQueue& operator=(const SubChunkQueue&) = delete;

        void SetCenter(int x, int z) {
            if (x == cx && z == cz)
                return;
            cx = x;
            cz = z;
            for (auto& item : heap)
                item.distance = Distance(item.column->first);
            std::make_heap(heap.begin(), heap.end(), Later);
        }

        void push(const Key& key) {
            const auto [dimension, x, y, z] = key;
            auto [column, added] = columns.try_emplace(Column{dimension, x, z});
            auto& ys = column->second;
            const auto where = std::lower_bound(ys.begin(), ys.end(), y, std::greater<int>{});
            if (where != ys.end() && *where == y)
                return;
            ys.insert(where, y);
            ++slots;
            if (added) {
                heap.push_back({Distance(column->first), column});
                std::push_heap(heap.begin(), heap.end(), Later);
            }
        }
        Key front() const {
            const auto& column = *heap.front().column;
            const auto [dimension, x, z] = column.first;
            return {dimension, x, column.second.back(), z};
        }
        void pop() {
            auto column = heap.front().column;
            column->second.pop_back();
            --slots;
            if (column->second.empty()) {
                std::pop_heap(heap.begin(), heap.end(), Later);
                heap.pop_back();
                columns.erase(column);
            }
        }
        template <class Pred> void EraseIf(Pred&& discard) {
            const auto removed = std::erase_if(heap, [&](const Entry& entry) {
                const auto [dimension, x, z] = entry.column->first;
                auto& ys = entry.column->second;
                slots -= std::erase_if(ys, [&](int y) {
                    return discard(Key{dimension, x, y, z});
                });
                if (!ys.empty())
                    return false;
                columns.erase(entry.column);
                return true;
            });
            if (removed)
                std::make_heap(heap.begin(), heap.end(), Later);
        }
        void clear() {
            heap.clear();
            columns.clear();
            slots = 0;
        }
        bool empty() const {
            return heap.empty();
        }
        size_t size() const {
            return slots;
        }

    private:
        using Column = std::tuple<int, int, int>;
        using Columns = std::map<Column, std::vector<int>>;
        // A sum of two squared differences of int32 coordinates takes 65 bits.
        using Rank = std::pair<bool, uint64_t>;
        struct Entry {
            Rank distance;
            Columns::iterator column;
        };
        Rank Distance(const Column& column) const {
            const uint64_t dx = int64_t(std::get<1>(column)) - cx;
            const uint64_t dz = int64_t(std::get<2>(column)) - cz;
            const uint64_t sum = dx * dx + dz * dz;
            return {sum < dx * dx, sum};
        }
        static bool Later(const Entry& a, const Entry& b) {
            return a.distance != b.distance ? a.distance > b.distance : a.column->first > b.column->first;
        }
        int cx = 0, cz = 0;
        size_t slots = 0;
        Columns columns;
        std::vector<Entry> heap;
    };
}
