#pragma once

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <vector>

namespace perlin::bedrock {
    class SubChunkQueue {
    public:
        struct Key {
            int dimension;
            int x;
            int y;
            int z;

            auto operator<=>(const Key&) const = default;
        };

        SubChunkQueue() = default;
        SubChunkQueue(const SubChunkQueue&) = delete;
        SubChunkQueue& operator=(const SubChunkQueue&) = delete;

        [[nodiscard]] bool empty() const noexcept {
            return heap.empty();
        }

        [[nodiscard]] std::size_t size() const noexcept {
            return pendingCount;
        }

        void setCenter(int x, int z) {
            if (x == centerX && z == centerZ) {
                return;
            }

            centerX = x;
            centerZ = z;
            for (auto& entry : heap) {
                entry.distance = distanceTo(entry.column->first);
            }
            std::ranges::make_heap(heap, later);
        }

        void push(Key key) {
            auto [column, inserted] = columns.try_emplace(Column{key.dimension, key.x, key.z});
            auto& heights = column->second;

            // Descending order keeps the lowest pending subchunk at the back.
            const auto position = std::ranges::lower_bound(heights, key.y, std::greater{});
            if (position != heights.end() && *position == key.y) {
                return;
            }

            heights.insert(position, key.y);
            ++pendingCount;

            if (inserted) {
                heap.push_back({distanceTo(column->first), column});
                std::ranges::push_heap(heap, later);
            }
        }

        [[nodiscard]] Key front() const {
            const auto& [column, heights] = *heap.front().column;
            return column.atHeight(heights.back());
        }

        void pop() {
            const auto column = heap.front().column;
            auto& heights = column->second;
            heights.pop_back();
            --pendingCount;

            if (heights.empty()) {
                std::ranges::pop_heap(heap, later);
                heap.pop_back();
                columns.erase(column);
            }
        }

        template <std::predicate<Key> Predicate> void eraseIf(Predicate discard) {
            const auto removedColumns = std::erase_if(heap, [&](const Entry& entry) {
                auto& [column, heights] = *entry.column;
                pendingCount -= std::erase_if(heights, [&](int y) {
                    return discard(column.atHeight(y));
                });

                if (!heights.empty()) {
                    return false;
                }

                columns.erase(entry.column);
                return true;
            });

            if (removedColumns != 0) {
                std::ranges::make_heap(heap, later);
            }
        }

        void clear() noexcept {
            heap.clear();
            columns.clear();
            pendingCount = 0;
        }

    private:
        struct Column {
            int dimension;
            int x;
            int z;

            auto operator<=>(const Column&) const = default;

            [[nodiscard]] constexpr Key atHeight(int y) const noexcept {
                return {dimension, x, y, z};
            }
        };

        // The sum of two squared 32-bit coordinate differences can require 65 bits.
        struct SquaredDistance {
            bool carry;
            std::uint64_t low;

            auto operator<=>(const SquaredDistance&) const = default;
        };

        using Columns = std::map<Column, std::vector<int>>;

        struct Entry {
            SquaredDistance distance;
            Columns::iterator column;
        };

        [[nodiscard]] SquaredDistance distanceTo(const Column& column) const noexcept {
            const auto dx = static_cast<std::uint64_t>(std::int64_t{column.x} - centerX);
            const auto dz = static_cast<std::uint64_t>(std::int64_t{column.z} - centerZ);
            const auto xSquared = dx * dx;
            const auto sum = xSquared + dz * dz;
            return {sum < xSquared, sum};
        }

        static bool later(const Entry& left, const Entry& right) noexcept {
            if (left.distance != right.distance) {
                return left.distance > right.distance;
            }
            return left.column->first > right.column->first;
        }

        int centerX = 0;
        int centerZ = 0;
        std::size_t pendingCount = 0;
        Columns columns;
        std::vector<Entry> heap;
    };
}
