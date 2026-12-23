#include "client/systems/model/system/BoatRowingSystem.hpp"

#include "client/systems/model/component/Actor.hpp"

namespace perlin::entity {
    void rowBoats(entt::registry& world) {
        for (const auto [handle, e] : world.view<Actor>().each()) {
            if (!e.javaEdition || (e.type != "minecraft:boat" && e.type != "minecraft:chest_boat")) {
                continue;
            }
            for (const int side : {0, 1}) {
                const auto paddle = e.props.find(side == 0 ? "java_left_paddle" : "java_right_paddle");
                const bool rowing = paddle != e.props.end() && paddle->second != 0;
                e.javaRowing[side] = rowing ? e.javaRowing[side] + 0.3926991f : 0.0f;
            }
        }
    }
}
