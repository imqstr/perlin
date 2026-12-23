#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <queue>
#include <unordered_map>
#include <vector>

namespace perlin::server::navigation {
    struct Node {
        int x = 0, y = 0, z = 0;
        bool operator==(const Node&) const = default;
    };
    struct Hash {
        size_t operator()(Node n) const noexcept {
            uint64_t h = static_cast<uint32_t>(n.x);
            h = h * 0x9e3779b185ebca87ull + static_cast<uint32_t>(n.z);
            h = h * 0xc2b2ae3d27d4eb4full + static_cast<uint32_t>(n.y);
            return static_cast<size_t>(h ^ (h >> 32));
        }
    };
    inline int Distance(Node a, Node b) {
        return std::abs(a.x - b.x) + std::abs(a.z - b.z) + std::abs(a.y - b.y);
    }
    // Bounded four-neighbour ground A*. The callbacks are the world's body-specific
    // occupancy, support, hazard and step-transition checks. No chunks are loaded.
    // A closest reachable partial route is returned when the target is outside the budget.
    template <class CanStand, class CanMove>
    std::vector<Node> Find(Node start, Node goal, CanStand stand, CanMove move, int budget = 384) {
        struct Record {
            int g;
            Node parent;
        };
        struct Entry {
            int score, g;
            Node n;
        };
        struct Later {
            bool operator()(const Entry& a, const Entry& b) const {
                return a.score > b.score || (a.score == b.score && a.g < b.g);
            }
        };
        std::priority_queue<Entry, std::vector<Entry>, Later> queue;
        std::unordered_map<Node, Record, Hash> records;
        records.reserve(static_cast<size_t>(budget) * 2);
        records.emplace(start, Record{0, start});
        queue.push({Distance(start, goal) * 10, 0, start});
        Node best = start;
        int bestH = Distance(start, goal);
        int visited = 0;
        constexpr std::array<std::array<int, 2>, 4> dirs = {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
        while (!queue.empty() && visited < budget) {
            auto cur = queue.top();
            queue.pop();
            const auto found = records.find(cur.n);
            if (found == records.end() || found->second.g != cur.g)
                continue;
            ++visited;
            const int h = Distance(cur.n, goal);
            if (h < bestH) {
                bestH = h;
                best = cur.n;
            }
            if (h <= 1) {
                best = cur.n;
                break;
            }
            for (auto d : dirs) {
                for (int dy : {0, 1, -1, -2, -3}) {
                    const Node next{cur.n.x + d[0], cur.n.y + dy, cur.n.z + d[1]};
                    if (std::abs(next.x - start.x) > 32 || std::abs(next.z - start.z) > 32 ||
                        std::abs(next.y - start.y) > 12)
                        continue;
                    if (!stand(next) || !move(cur.n, next))
                        continue;
                    const int g = cur.g + 10 + std::abs(dy) * 4;
                    const auto it = records.find(next);
                    if (it == records.end() || g < it->second.g) {
                        records.insert_or_assign(next, Record{g, cur.n});
                        queue.push({g + Distance(next, goal) * 10, g, next});
                    }
                    break; // choose the first reachable surface of this column
                }
            }
        }
        std::vector<Node> route;
        for (Node n = best; n != start; n = records.at(n).parent)
            route.push_back(n);
        std::reverse(route.begin(), route.end());
        return route;
    }
}
