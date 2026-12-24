#include "world/actor/ai/GroundNavigation.hpp"
#include <iostream>
using namespace perlin::server::navigation;
int main() {
    // Wall at x=2; the only passable gap is z=3. A hole and lava block a shortcut.
    auto stand = [](Node n) {
        return n.y == 64 && n.x >= 0 && n.x <= 7 && n.z >= 0 && n.z <= 6 && !(n.x == 2 && n.z != 3) &&
               !(n.x == 4 && n.z == 3);
    };
    auto move = [](Node, Node) {
        return true;
    };
    auto path = Find(Node{0, 64, 0}, Node{6, 64, 0}, stand, move);
    if (path.empty() || Distance(path.back(), {6, 64, 0}) > 1)
        return 1;
    Node previous{0, 64, 0};
    bool gap = false;
    for (Node n : path) {
        if (!stand(n) || Distance(previous, n) != 1)
            return 2;
        gap |= n.x == 2 && n.z == 3;
        previous = n;
    }
    if (!gap)
        return 3;
    auto stairs = [](Node n) {
        return n.x >= 0 && n.x <= 5 && n.z == 0 && n.y == 64 + n.x;
    };
    path = Find(Node{0, 64, 0}, Node{5, 69, 0}, stairs, move);
    if (path.empty() || path.back() != Node{5, 69, 0})
        return 4;
    auto isolated = [](Node n) {
        return n == Node{0, 64, 0};
    };
    if (!Find(Node{0, 64, 0}, Node{5, 64, 0}, isolated, move).empty())
        return 5;
    std::cout << "Ground navigation: wall, gap, stairs, unreachable target passed\n";
    return 0;
}
