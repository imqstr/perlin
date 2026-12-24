#include "world/actor/access/Grid.hpp"

#include "world/actor/component/Dying.hpp"
#include "world/actor/component/Position.hpp"

#include <vector>

namespace perlin::server::actor {
    void Grid::rebuild(const entt::registry& world, const std::vector<entt::entity>& actors) {
        for (auto& [cell, list] : lists) {
            list.clear();
        }
        for (const auto actor : actors) {
            if (world.valid(actor) && !world.all_of<Dying>(actor)) {
                const auto& position = world.get<Position>(actor);
                lists[key(column(position.x), column(position.z))].push_back(actor);
            }
        }
        if (lists.size() > 4 * actors.size() + 1024) {
            std::erase_if(lists, [](const auto& cell) {
                return cell.second.empty();
            });
        }
    }
}
